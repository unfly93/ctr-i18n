/*
 * Host PC unit test suite for ctr-i18n (compiled with -std=c11 -Wall -Wextra -Werror)
 * Copyright (c) 2026 unfly93
 * SPDX-License-Identifier: MIT
 */

#define _POSIX_C_SOURCE 200809L

#include "ctr_i18n.h"
#include "ctr_i18n_3ds.h"
#include "test_i18n_ids.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int g_failures = 0;

#define ASSERT_TRUE(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, #cond); \
        g_failures++; \
    } \
} while (0)

#define ASSERT_EQ_UINT(a, b) do { \
    size_t _a = (size_t)(a); \
    size_t _b = (size_t)(b); \
    if (_a != _b) { \
        fprintf(stderr, "FAIL [%s:%d]: %s (%zu) != %s (%zu)\n", \
                __FILE__, __LINE__, #a, _a, #b, _b); \
        g_failures++; \
    } \
} while (0)

#define ASSERT_STREQ(a, b) do { \
    const char* _a = (a); \
    const char* _b = (b); \
    if (!_a || !_b || strcmp(_a, _b) != 0) { \
        fprintf(stderr, "FAIL [%s:%d]: %s (\"%s\") != %s (\"%s\")\n", \
                __FILE__, __LINE__, #a, _a ? _a : "(null)", #b, _b ? _b : "(null)"); \
        g_failures++; \
    } \
} while (0)

static bool write_text_file(const char* path, const char* data, size_t len) {
    FILE* fp = fopen(path, "wb");
    if (!fp) {
        return false;
    }
    size_t w = fwrite(data, 1u, len, fp);
    fclose(fp);
    return w == len;
}

static void test_init_validation_and_uninit_safety(void) {
    /* Before init: safe empty string returns */
    ASSERT_STREQ(ctr_i18n_tr(TEST_STR_TITLE), "");
    ASSERT_EQ_UINT(ctr_i18n_lang_count(), 0u);

    /* Reject NULL table */
    ASSERT_TRUE(!ctr_i18n_init(NULL, NULL));

    /* Reject str_count > CTR_I18N_MAX_STRINGS */
    CtrI18nTable oversized = g_test_i18n_table;
    oversized.str_count = CTR_I18N_MAX_STRINGS + 1u;
    ASSERT_TRUE(!ctr_i18n_init(&oversized, NULL));

    /* Reject invalid fallback_lang_index */
    CtrI18nTable bad_fb = g_test_i18n_table;
    bad_fb.fallback_lang_index = bad_fb.lang_count;
    ASSERT_TRUE(!ctr_i18n_init(&bad_fb, NULL));

    /* Valid init */
    ASSERT_TRUE(ctr_i18n_init(&g_test_i18n_table, NULL));
    ASSERT_EQ_UINT(ctr_i18n_lang_count(), 3u);
    ASSERT_STREQ(ctr_i18n_active_code(), "en");
    ASSERT_STREQ(ctr_i18n_tr(TEST_STR_TITLE), "Hello 3DS");
    ASSERT_STREQ(ctr_i18n_tr(9999u), "");
}

static void test_builtin_lookup_and_cycling(void) {
    ASSERT_TRUE(ctr_i18n_init(&g_test_i18n_table, NULL));

    /* Built-in order: 0=en, 1=zh-CN, 2=ja */
    ASSERT_EQ_UINT(ctr_i18n_get_lang(), 0u);
    ASSERT_STREQ(ctr_i18n_lang_code(0u), "en");
    ASSERT_STREQ(ctr_i18n_lang_code(1u), "zh-CN");
    ASSERT_STREQ(ctr_i18n_lang_code(2u), "ja");
    ASSERT_STREQ(ctr_i18n_lang_code(99u), "en");

    ASSERT_EQ_UINT(ctr_i18n_next_lang(), 1u);
    ASSERT_STREQ(ctr_i18n_active_code(), "zh-CN");
    ASSERT_STREQ(ctr_i18n_tr(TEST_STR_TITLE), "你好 3DS");
    ASSERT_STREQ(ctr_i18n_tr(TEST_STR_ONLY_EN), "简体中文已翻译");

    ASSERT_EQ_UINT(ctr_i18n_next_lang(), 2u);
    ASSERT_STREQ(ctr_i18n_active_code(), "ja");
    ASSERT_STREQ(ctr_i18n_tr(TEST_STR_TITLE), "こんにちは 3DS");
    /* ja.json intentionally omits ONLY_EN -> falls back to English */
    ASSERT_STREQ(ctr_i18n_tr(TEST_STR_ONLY_EN), "Fallback English Only");

    /* Wrap around to 0=en */
    ASSERT_EQ_UINT(ctr_i18n_next_lang(), 0u);
    ASSERT_STREQ(ctr_i18n_active_code(), "en");

    /* Out of range set_lang fails safely */
    ASSERT_TRUE(!ctr_i18n_set_lang(42u));
    ASSERT_EQ_UINT(ctr_i18n_get_lang(), 0u);
}

static void test_normalize_code(void) {
    char buf[CTR_I18N_CODE_MAX];

    ASSERT_STREQ(ctr_i18n_normalize_code("ZH", buf, sizeof(buf)), "zh-CN");
    ASSERT_STREQ(ctr_i18n_normalize_code("zh_cn", buf, sizeof(buf)), "zh-CN");
    ASSERT_STREQ(ctr_i18n_normalize_code("zh-Hans", buf, sizeof(buf)), "zh-CN");
    ASSERT_STREQ(ctr_i18n_normalize_code("  zh-SG  ", buf, sizeof(buf)), "zh-CN");
    ASSERT_STREQ(ctr_i18n_normalize_code("TW", buf, sizeof(buf)), "zh-TW");
    ASSERT_STREQ(ctr_i18n_normalize_code("zh_Hant", buf, sizeof(buf)), "zh-TW");
    ASSERT_STREQ(ctr_i18n_normalize_code("zh-HK", buf, sizeof(buf)), "zh-TW");
    ASSERT_STREQ(ctr_i18n_normalize_code("JP", buf, sizeof(buf)), "ja");
    ASSERT_STREQ(ctr_i18n_normalize_code("ja_JP", buf, sizeof(buf)), "ja");
    ASSERT_STREQ(ctr_i18n_normalize_code("en_US", buf, sizeof(buf)), "en");
    ASSERT_STREQ(ctr_i18n_normalize_code("FR", buf, sizeof(buf)), "fr");
    ASSERT_STREQ(ctr_i18n_normalize_code("KR", buf, sizeof(buf)), "ko");

    /* Community BCP-47 codes preserved with canonical casing */
    ASSERT_STREQ(ctr_i18n_normalize_code("PL", buf, sizeof(buf)), "pl");
    ASSERT_STREQ(ctr_i18n_normalize_code("pt_br", buf, sizeof(buf)), "pt-BR");
    ASSERT_STREQ(ctr_i18n_normalize_code("sr_latn", buf, sizeof(buf)), "sr-Latn");

    /* Invalid / traversal / empty -> fallback "en" */
    ASSERT_STREQ(ctr_i18n_normalize_code(NULL, buf, sizeof(buf)), "en");
    ASSERT_STREQ(ctr_i18n_normalize_code("", buf, sizeof(buf)), "en");
    ASSERT_STREQ(ctr_i18n_normalize_code("../etc/passwd", buf, sizeof(buf)), "en");
    ASSERT_STREQ(ctr_i18n_normalize_code("a/b", buf, sizeof(buf)), "en");
    ASSERT_STREQ(ctr_i18n_normalize_code("zh\\cn", buf, sizeof(buf)), "en");
    ASSERT_STREQ(ctr_i18n_normalize_code("1234", buf, sizeof(buf)), "en");
    ASSERT_STREQ(ctr_i18n_normalize_code("en-", buf, sizeof(buf)), "en");
}

static void test_printf_validator(void) {
    /* Valid compatible formats */
    ASSERT_TRUE(ctr_i18n_fmt_compatible("Hello", "Bonjour"));
    ASSERT_TRUE(ctr_i18n_fmt_compatible("100%% done", "Fait 100%%"));
    ASSERT_TRUE(ctr_i18n_fmt_compatible("%03lX", "%X"));
    ASSERT_TRUE(ctr_i18n_fmt_compatible("%02d", "%d"));
    ASSERT_TRUE(ctr_i18n_fmt_compatible("%zu", "%u"));
    ASSERT_TRUE(ctr_i18n_fmt_compatible("%.2f", "%.4f"));
    ASSERT_TRUE(ctr_i18n_fmt_compatible("Bound %s to %d", "%2$d: %1$s"));
    ASSERT_TRUE(ctr_i18n_fmt_compatible("Repeat %s", "%1$s / %1$s"));
    ASSERT_TRUE(ctr_i18n_fmt_compatible("%*.*s", "%*.*s"));
    ASSERT_TRUE(ctr_i18n_fmt_compatible("%*.*s", "%3$*1$.*2$s"));

    /* Incompatible / dangerous formats */
    ASSERT_TRUE(!ctr_i18n_fmt_compatible("%s %d", "%d %s"));        /* swapped order */
    ASSERT_TRUE(!ctr_i18n_fmt_compatible("%s", "%p"));              /* %s vs %p */
    ASSERT_TRUE(!ctr_i18n_fmt_compatible("%ld", "%lld"));           /* ARM32 32-bit vs 64-bit */
    ASSERT_TRUE(!ctr_i18n_fmt_compatible("%zu", "%llu"));           /* ARM32 32-bit vs 64-bit */
    ASSERT_TRUE(!ctr_i18n_fmt_compatible("%d", "%u"));              /* signed vs unsigned */
    ASSERT_TRUE(!ctr_i18n_fmt_compatible("%*.*s", "%*s"));          /* missing dynamic prec */
    ASSERT_TRUE(!ctr_i18n_fmt_compatible("%s %d", "%1$s %d"));      /* mixed positional/seq */
    ASSERT_TRUE(!ctr_i18n_fmt_compatible("%s", "%2$s"));            /* positional gap */
    ASSERT_TRUE(!ctr_i18n_fmt_compatible("%s", "%1$s %1$d"));       /* conflicting slot type */
    ASSERT_TRUE(!ctr_i18n_fmt_compatible("%d", "%n"));              /* forbidden %n */
    ASSERT_TRUE(!ctr_i18n_fmt_compatible("Hello", "Hello %"));      /* dangling % */
    ASSERT_TRUE(!ctr_i18n_fmt_compatible("%s", "%s %s"));           /* extra arg */
}

static void test_sd_overrides_and_security(void) {
    char tmp_dir[] = "/tmp/ctr_i18n_test_XXXXXX";
    char* dir = mkdtemp(tmp_dir);
    ASSERT_TRUE(dir != NULL);
    if (!dir) {
        return;
    }

    char path_zh[256];
    char path_fr[256];
    char path_es[256];
    char path_ptbr[256];
    char path_empty[256];
    char path_junk[256];
    char path_txt[256];
    char path_hidden[256];
    snprintf(path_zh, sizeof(path_zh), "%s/zh-CN.json", dir);
    snprintf(path_fr, sizeof(path_fr), "%s/fr.json", dir);
    snprintf(path_es, sizeof(path_es), "%s/es.json", dir);
    snprintf(path_ptbr, sizeof(path_ptbr), "%s/pt-BR.json", dir);
    snprintf(path_empty, sizeof(path_empty), "%s/de.json", dir);
    snprintf(path_junk, sizeof(path_junk), "%s/1234.json", dir);
    snprintf(path_txt, sizeof(path_txt), "%s/readme.txt", dir);
    snprintf(path_hidden, sizeof(path_hidden), "%s/.hidden.json", dir);

    /* 1. Built-in partial override (zh-CN) with UTF-8 BOM, non-string metadata, and one bad printf */
    const char zh_json[] =
        "\xEF\xBB\xBF"
        "{\n"
        "  \"_meta\": {\"author\": \"tester\", \"ver\": 2, \"flags\": [true, false, null]},\n"
        "  \"TITLE\": \"自定义标题 \\uD83D\\uDE80\",\n"
        "  \"BOUND_FMT\": \"错误占位符 %d %s\",\n"
        "  \"PROGRESS\": \"进度 %u%% (%04X)\"\n"
        "}\n";
    ASSERT_TRUE(write_text_file(path_zh, zh_json, sizeof(zh_json) - 1u));

    /* 2. Unbundled community language pack (fr.json & es.json) */
    const char fr_json[] =
        "{\n"
        "  \"TITLE\": \"Bonjour 3DS\",\n"
        "  \"WELCOME\": \"Bienvenue, %s !\"\n"
        "}\n";
    ASSERT_TRUE(write_text_file(path_fr, fr_json, sizeof(fr_json) - 1u));

    const char es_json[] =
        "{\n"
        "  \"TITLE\": \"Hola 3DS\"\n"
        "}\n";
    ASSERT_TRUE(write_text_file(path_es, es_json, sizeof(es_json) - 1u));

    /* 3. Custom BCP-47 region pack (pt-BR.json) */
    const char ptbr_json[] =
        "{\n"
        "  \"TITLE\": \"Ola 3DS Brasil\"\n"
        "}\n";
    ASSERT_TRUE(write_text_file(path_ptbr, ptbr_json, sizeof(ptbr_json) - 1u));

    /* 4. Empty community file (de.json) -> should fail switch atomically */
    const char empty_json[] = "{ \"UNKNOWN_KEY\": \"ignored\" }";
    ASSERT_TRUE(write_text_file(path_empty, empty_json, sizeof(empty_json) - 1u));

    /* 5. Non-language files to verify ctr_i18n_list_available() filtering */
    ASSERT_TRUE(write_text_file(path_junk, "{}", 2u));
    ASSERT_TRUE(write_text_file(path_txt, "hello", 5u));
    ASSERT_TRUE(write_text_file(path_hidden, "{}", 2u));

    /* Initialize with trailing slash to test path joining normalization */
    char dir_slash[256];
    snprintf(dir_slash, sizeof(dir_slash), "%s/", dir);
    ASSERT_TRUE(ctr_i18n_init(&g_test_i18n_table, dir_slash));

    /* Verify ctr_i18n_list_available(): built-ins + valid SD *.json, deduplicated & sorted */
    char avail[16][CTR_I18N_CODE_MAX];
    size_t avail_n = ctr_i18n_list_available(avail, 16u);
    /* Expected: de, en, es, fr, ja, pt-BR, zh-CN (7 total; zh-CN deduped; 1234/txt/hidden ignored) */
    ASSERT_EQ_UINT(avail_n, 7u);
    ASSERT_STREQ(avail[0], "de");
    ASSERT_STREQ(avail[1], "en");
    ASSERT_STREQ(avail[2], "es");
    ASSERT_STREQ(avail[3], "fr");
    ASSERT_STREQ(avail[4], "ja");
    ASSERT_STREQ(avail[5], "pt-BR");
    ASSERT_STREQ(avail[6], "zh-CN");

    /* Switch to built-in zh-CN via alias "zh_cn" -> loads partial override */
    ASSERT_TRUE(ctr_i18n_set_by_code("zh_cn"));
    ASSERT_STREQ(ctr_i18n_active_code(), "zh-CN");
    /* Surrogate pair \uD83D\uDE80 -> UTF-8 rocket F0 9F 9A 80 */
    ASSERT_STREQ(ctr_i18n_tr(TEST_STR_TITLE), "自定义标题 \xF0\x9F\x9A\x80");
    ASSERT_STREQ(ctr_i18n_tr(TEST_STR_PROGRESS), "进度 %u%% (%04X)");
    /* Bad printf override for BOUND_FMT was rejected -> keeps built-in zh-CN string! */
    ASSERT_STREQ(ctr_i18n_tr(TEST_STR_BOUND_FMT), "已将 %1$s 绑定到槽位 %2$d");
    /* Un-overridden key keeps built-in zh-CN */
    ASSERT_STREQ(ctr_i18n_tr(TEST_STR_WELCOME), "欢迎，%s！");

    /* Switch to unbundled community language fr.json -> missing keys fall back to English */
    ASSERT_TRUE(ctr_i18n_set_by_code("fr"));
    ASSERT_STREQ(ctr_i18n_active_code(), "fr");
    ASSERT_STREQ(ctr_i18n_tr(TEST_STR_TITLE), "Bonjour 3DS");
    ASSERT_STREQ(ctr_i18n_tr(TEST_STR_WELCOME), "Bienvenue, %s !");
    ASSERT_STREQ(ctr_i18n_tr(TEST_STR_ONLY_EN), "Fallback English Only");

    /* BCP-47 primary-subtag downgrade: fr-CA -> fr, es-MX -> es */
    ASSERT_TRUE(ctr_i18n_set_by_code("es-MX"));
    ASSERT_STREQ(ctr_i18n_active_code(), "es");
    ASSERT_STREQ(ctr_i18n_tr(TEST_STR_TITLE), "Hola 3DS");

    ASSERT_TRUE(ctr_i18n_set_by_code("fr-CA"));
    ASSERT_STREQ(ctr_i18n_active_code(), "fr");
    ASSERT_STREQ(ctr_i18n_tr(TEST_STR_TITLE), "Bonjour 3DS");

    /* Chinese script safety: zh-TW and zh-HK MUST NOT silently downgrade to zh-CN! */
    ASSERT_TRUE(!ctr_i18n_set_by_code("zh-TW"));
    ASSERT_TRUE(!ctr_i18n_set_by_code("zh-HK"));
    ASSERT_STREQ(ctr_i18n_active_code(), "fr");

    /* Switch to pt_br -> normalized to pt-BR -> exact match loads pt-BR.json */
    ASSERT_TRUE(ctr_i18n_set_by_code("pt_br"));
    ASSERT_STREQ(ctr_i18n_active_code(), "pt-BR");
    ASSERT_STREQ(ctr_i18n_tr(TEST_STR_TITLE), "Ola 3DS Brasil");
    ASSERT_STREQ(ctr_i18n_tr(TEST_STR_WELCOME), "Welcome, %s!");

    /* Failed switch (missing or empty de.json) must preserve pt-BR and its overrides! */
    ASSERT_TRUE(!ctr_i18n_set_by_code("ko"));
    ASSERT_STREQ(ctr_i18n_active_code(), "pt-BR");
    ASSERT_STREQ(ctr_i18n_tr(TEST_STR_TITLE), "Ola 3DS Brasil");

    ASSERT_TRUE(!ctr_i18n_set_by_code("de"));
    ASSERT_STREQ(ctr_i18n_active_code(), "pt-BR");
    ASSERT_STREQ(ctr_i18n_tr(TEST_STR_TITLE), "Ola 3DS Brasil");

    /* Path traversal attempts must be blocked */
    ASSERT_TRUE(!ctr_i18n_set_by_code("../fr"));
    ASSERT_TRUE(!ctr_i18n_set_by_code("sub/fr"));
    ASSERT_TRUE(!ctr_i18n_set_by_code("sub\\fr"));
    ASSERT_STREQ(ctr_i18n_active_code(), "pt-BR");
    ASSERT_STREQ(ctr_i18n_tr(TEST_STR_TITLE), "Ola 3DS Brasil");

    ASSERT_EQ_UINT(ctr_i18n_load_override("../fr"), 0u);
    ASSERT_EQ_UINT(ctr_i18n_load_override("a/b"), 0u);
    ASSERT_EQ_UINT(ctr_i18n_load_override("a\\b"), 0u);
    /* Rejected traversal must not wipe active overrides */
    ASSERT_STREQ(ctr_i18n_tr(TEST_STR_TITLE), "Ola 3DS Brasil");

    /* Whitespace-padded English code works symmetrically with other codes */
    ASSERT_TRUE(ctr_i18n_set_by_code("  en  "));
    ASSERT_STREQ(ctr_i18n_active_code(), "en");

    unlink(path_zh);
    unlink(path_fr);
    unlink(path_es);
    unlink(path_ptbr);
    unlink(path_empty);
    unlink(path_junk);
    unlink(path_txt);
    unlink(path_hidden);
    rmdir(dir);
}

static void test_json_edge_cases_and_pool_overflow(void) {
    ASSERT_TRUE(ctr_i18n_init(&g_test_i18n_table, NULL));

    /* Reject \u0000 and lone surrogates, keep valid sibling entries */
    const char edge_json[] =
        "{\n"
        "  \"TITLE\": \"bad\\u0000nul\",\n"
        "  \"WELCOME\": \"lone_hi\\uD83D %s\",\n"
        "  \"PROGRESS\": \"lone_lo\\uDE00 %u%% (%03lX)\",\n"
        "  \"ONLY_EN\": \"Valid After Bad Entries\"\n"
        "}\n";
    size_t loaded = ctr_i18n_load_override_mem(edge_json, sizeof(edge_json) - 1u);
    ASSERT_EQ_UINT(loaded, 1u);
    ASSERT_STREQ(ctr_i18n_tr(TEST_STR_TITLE), "Hello 3DS");
    ASSERT_STREQ(ctr_i18n_tr(TEST_STR_WELCOME), "Welcome, %s!");
    ASSERT_STREQ(ctr_i18n_tr(TEST_STR_ONLY_EN), "Valid After Bad Entries");

    /* Trailing comma stops cleanly and preserves earlier valid entries */
    const char trailing_comma[] = "{\"TITLE\":\"Before Comma\",}";
    ASSERT_EQ_UINT(ctr_i18n_load_override_mem(trailing_comma, sizeof(trailing_comma) - 1u), 1u);
    ASSERT_STREQ(ctr_i18n_tr(TEST_STR_TITLE), "Before Comma");

    /* Pool overflow test: huge UTF-8 string (> CTR_I18N_OVERRIDE_POOL_SIZE) is discarded whole */
    size_t huge_chars = (CTR_I18N_OVERRIDE_POOL_SIZE / 3u) + 100u;
    size_t buf_sz = huge_chars * 3u + 128u;
    char* huge_json = (char*)malloc(buf_sz);
    ASSERT_TRUE(huge_json != NULL);
    if (huge_json) {
        size_t pos = 0u;
        const char* prefix = "{\"TITLE\":\"";
        memcpy(huge_json + pos, prefix, strlen(prefix));
        pos += strlen(prefix);
        for (size_t i = 0u; i < huge_chars; ++i) {
            /* 3-byte UTF-8 CJK character '设' (E8 AE BE) */
            huge_json[pos++] = (char)0xE8;
            huge_json[pos++] = (char)0xAE;
            huge_json[pos++] = (char)0xBE;
        }
        const char* suffix = "\",\"ONLY_EN\":\"Small Fits\"}";
        memcpy(huge_json + pos, suffix, strlen(suffix));
        pos += strlen(suffix);
        huge_json[pos] = '\0';

        size_t n = ctr_i18n_load_override_mem(huge_json, pos);
        /* Huge TITLE discarded without truncated UTF-8; Small ONLY_EN fits cleanly! */
        ASSERT_EQ_UINT(n, 1u);
        ASSERT_STREQ(ctr_i18n_tr(TEST_STR_TITLE), "Hello 3DS");
        ASSERT_STREQ(ctr_i18n_tr(TEST_STR_ONLY_EN), "Small Fits");
        free(huge_json);
    }
}

static void test_3ds_cfg_language_mapping(void) {
    ASSERT_STREQ(ctr_i18n_3ds_lang_from_cfg(0u), "ja");
    ASSERT_STREQ(ctr_i18n_3ds_lang_from_cfg(1u), "en");
    ASSERT_STREQ(ctr_i18n_3ds_lang_from_cfg(2u), "fr");
    ASSERT_STREQ(ctr_i18n_3ds_lang_from_cfg(3u), "de");
    ASSERT_STREQ(ctr_i18n_3ds_lang_from_cfg(4u), "it");
    ASSERT_STREQ(ctr_i18n_3ds_lang_from_cfg(5u), "es");
    ASSERT_STREQ(ctr_i18n_3ds_lang_from_cfg(6u), "zh-CN");
    ASSERT_STREQ(ctr_i18n_3ds_lang_from_cfg(7u), "ko");
    ASSERT_STREQ(ctr_i18n_3ds_lang_from_cfg(8u), "nl");
    ASSERT_STREQ(ctr_i18n_3ds_lang_from_cfg(9u), "pt");
    ASSERT_STREQ(ctr_i18n_3ds_lang_from_cfg(10u), "ru");
    ASSERT_STREQ(ctr_i18n_3ds_lang_from_cfg(11u), "zh-TW");
    ASSERT_STREQ(ctr_i18n_3ds_lang_from_cfg(12u), "en");
    ASSERT_STREQ(ctr_i18n_3ds_lang_from_cfg(255u), "en");

    char out[CTR_I18N_CODE_MAX];
    ASSERT_STREQ(ctr_i18n_3ds_resolve_lang("zh_cn", out, sizeof(out)), "zh-CN");
    ASSERT_STREQ(ctr_i18n_3ds_resolve_lang("auto", out, sizeof(out)), "en");
    ASSERT_STREQ(ctr_i18n_3ds_resolve_lang("AUTO", out, sizeof(out)), "en");
    ASSERT_STREQ(ctr_i18n_3ds_resolve_lang(NULL, out, sizeof(out)), "en");
}

typedef struct {
    const uint32_t* glyphs;
    size_t          count;
} MockFont;

static bool mock_has_glyph(uint32_t cp, void* ctx) {
    const MockFont* f = (const MockFont*)ctx;
    for (size_t i = 0u; i < f->count; ++i) {
        if (f->glyphs[i] == cp) {
            return true;
        }
    }
    return false;
}

static void test_generic_glyph_probing(void) {
    const uint32_t* cps = NULL;
    ASSERT_EQ_UINT(ctr_i18n_probe_codepoints("zh_cn", &cps), 3u);
    ASSERT_TRUE(cps != NULL && cps[0] == 0x8BBEu && cps[1] == 0x8FD9u && cps[2] == 0x4EECu);

    ASSERT_EQ_UINT(ctr_i18n_probe_codepoints("zh-HK", &cps), 4u);
    ASSERT_TRUE(cps != NULL && cps[0] == 0x55CEu && cps[3] == 0x6A94u);

    ASSERT_EQ_UINT(ctr_i18n_probe_codepoints("ko", &cps), 3u);
    ASSERT_EQ_UINT(ctr_i18n_probe_codepoints("ja", &cps), 3u);
    ASSERT_EQ_UINT(ctr_i18n_probe_codepoints("ru", &cps), 3u);

    cps = (const uint32_t*)0x1;
    ASSERT_EQ_UINT(ctr_i18n_probe_codepoints("en", &cps), 0u);
    ASSERT_TRUE(cps == NULL);

    /* NULL callback must always fail safely */
    ASSERT_TRUE(!ctr_i18n_font_supports_lang_cb("en", NULL, NULL));
    ASSERT_TRUE(!ctr_i18n_font_supports_lang_cb("zh-CN", NULL, NULL));

    /* Strict AND-logic check: missing even 1 probe codepoint returns false */
    const uint32_t partial_sc[] = { 0x8BBEu, 0x8FD9u }; /* missing 0x4EEC */
    const uint32_t full_sc[]    = { 0x8BBEu, 0x8FD9u, 0x4EECu };
    MockFont mf_partial = { partial_sc, 2u };
    MockFont mf_full    = { full_sc, 3u };
    ASSERT_TRUE(!ctr_i18n_font_supports_lang_cb("zh-CN", mock_has_glyph, &mf_partial));
    ASSERT_TRUE(ctr_i18n_font_supports_lang_cb("zh-CN", mock_has_glyph, &mf_full));
    ASSERT_TRUE(!ctr_i18n_font_supports_lang_cb("zh-TW", mock_has_glyph, &mf_full));
    ASSERT_TRUE(ctr_i18n_font_supports_lang_cb("en", mock_has_glyph, &mf_partial));
}

int main(void) {
    test_init_validation_and_uninit_safety();
    test_builtin_lookup_and_cycling();
    test_normalize_code();
    test_printf_validator();
    test_sd_overrides_and_security();
    test_json_edge_cases_and_pool_overflow();
    test_3ds_cfg_language_mapping();
    test_generic_glyph_probing();

    if (g_failures > 0) {
        fprintf(stderr, "FAILED: %d assertion(s) failed.\n", g_failures);
        return 1;
    }
    printf("ALL CTR-I18N HOST UNIT TESTS PASSED!\n");
    return 0;
}
