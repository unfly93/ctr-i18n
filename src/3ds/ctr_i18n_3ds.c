/*
 * ctr-i18n -- Optional Nintendo 3DS system language helper (libctru)
 * Copyright (c) 2026 unfly93
 * SPDX-License-Identifier: MIT
 */

#include "ctr_i18n_3ds.h"
#include "ctr_i18n.h"

#include <string.h>

#if defined(__3DS__) || defined(__unix__) || defined(__APPLE__)
#define CTR_I18N_HAS_DIRENT 1
#include <dirent.h>
#else
#define CTR_I18N_HAS_DIRENT 0
#endif

#ifdef __3DS__
#include <3ds.h>

_Static_assert(CFG_LANGUAGE_JP == 0, "CFG_LANGUAGE_JP mismatch");
_Static_assert(CFG_LANGUAGE_EN == 1, "CFG_LANGUAGE_EN mismatch");
_Static_assert(CFG_LANGUAGE_FR == 2, "CFG_LANGUAGE_FR mismatch");
_Static_assert(CFG_LANGUAGE_DE == 3, "CFG_LANGUAGE_DE mismatch");
_Static_assert(CFG_LANGUAGE_IT == 4, "CFG_LANGUAGE_IT mismatch");
_Static_assert(CFG_LANGUAGE_ES == 5, "CFG_LANGUAGE_ES mismatch");
_Static_assert(CFG_LANGUAGE_ZH == 6, "CFG_LANGUAGE_ZH mismatch");
_Static_assert(CFG_LANGUAGE_KO == 7, "CFG_LANGUAGE_KO mismatch");
_Static_assert(CFG_LANGUAGE_NL == 8, "CFG_LANGUAGE_NL mismatch");
_Static_assert(CFG_LANGUAGE_PT == 9, "CFG_LANGUAGE_PT mismatch");
_Static_assert(CFG_LANGUAGE_RU == 10, "CFG_LANGUAGE_RU mismatch");
_Static_assert(CFG_LANGUAGE_TW == 11, "CFG_LANGUAGE_TW mismatch");
#endif

static bool is_auto_keyword(const char* s) {
    if (!s) {
        return false;
    }
    return (s[0] == 'a' || s[0] == 'A') &&
           (s[1] == 'u' || s[1] == 'U') &&
           (s[2] == 't' || s[2] == 'T') &&
           (s[3] == 'o' || s[3] == 'O') &&
           (s[4] == '\0');
}

const char* ctr_i18n_3ds_lang_from_cfg(uint8_t cfg_lang) {
    static const char* const k_cfg_map[12] = {
        "ja",    /* 0:  CFG_LANGUAGE_JP */
        "en",    /* 1:  CFG_LANGUAGE_EN */
        "fr",    /* 2:  CFG_LANGUAGE_FR */
        "de",    /* 3:  CFG_LANGUAGE_DE */
        "it",    /* 4:  CFG_LANGUAGE_IT */
        "es",    /* 5:  CFG_LANGUAGE_ES */
        "zh-CN", /* 6:  CFG_LANGUAGE_ZH */
        "ko",    /* 7:  CFG_LANGUAGE_KO */
        "nl",    /* 8:  CFG_LANGUAGE_NL */
        "pt",    /* 9:  CFG_LANGUAGE_PT */
        "ru",    /* 10: CFG_LANGUAGE_RU */
        "zh-TW"  /* 11: CFG_LANGUAGE_TW */
    };
    if (cfg_lang < 12u) {
        return k_cfg_map[cfg_lang];
    }
    return "en";
}

const char* ctr_i18n_3ds_system_lang(void) {
#ifdef __3DS__
    u8 lang = CFG_LANGUAGE_EN;
    bool inited = R_SUCCEEDED(cfguInit());
    Result rc = CFGU_GetSystemLanguage(&lang);
    if (inited) {
        cfguExit();
    }
    if (R_FAILED(rc)) {
        return "en";
    }
    return ctr_i18n_3ds_lang_from_cfg((uint8_t)lang);
#else
    return "en";
#endif
}

const char* ctr_i18n_3ds_resolve_lang(const char* user_override, char* out_buf, size_t out_cap) {
    if (user_override && user_override[0] != '\0' && !is_auto_keyword(user_override)) {
        return ctr_i18n_normalize_code(user_override, out_buf, out_cap);
    }
    return ctr_i18n_normalize_code(ctr_i18n_3ds_system_lang(), out_buf, out_cap);
}

static char local_lower(char c) {
    return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

static bool streq_ci(const char* a, const char* b) {
    while (*a && *b) {
        if (local_lower(*a) != local_lower(*b)) {
            return false;
        }
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}

static bool is_valid_bcp47_stem(const char* stem, char* out_norm, size_t out_cap) {
    if (!stem || stem[0] == '\0' || strlen(stem) >= CTR_I18N_CODE_MAX) {
        return false;
    }
    if (strchr(stem, '/') != NULL || strchr(stem, '\\') != NULL || strchr(stem, '.') != NULL) {
        return false;
    }
    ctr_i18n_normalize_code(stem, out_norm, out_cap);
    if (strcmp(out_norm, "en") == 0) {
        return streq_ci(stem, "en") ||
               streq_ci(stem, "en-us") || streq_ci(stem, "en_us") ||
               streq_ci(stem, "en-gb") || streq_ci(stem, "en_gb") ||
               streq_ci(stem, "en-au") || streq_ci(stem, "en_au");
    }
    return true;
}

static void insert_unique_code(char out_codes[][CTR_I18N_CODE_MAX],
                               size_t* count,
                               size_t max_codes,
                               const char* code) {
    if (*count >= max_codes || !code || code[0] == '\0') {
        return;
    }
    for (size_t i = 0u; i < *count; ++i) {
        if (streq_ci(out_codes[i], code)) {
            return;
        }
    }
    size_t len = strlen(code);
    if (len >= CTR_I18N_CODE_MAX) {
        len = CTR_I18N_CODE_MAX - 1u;
    }
    memcpy(out_codes[*count], code, len);
    out_codes[*count][len] = '\0';
    (*count)++;
}

size_t ctr_i18n_list_available(char out_codes[][CTR_I18N_CODE_MAX], size_t max_codes) {
    if (!out_codes || max_codes == 0u) {
        return 0u;
    }

    size_t count = 0u;

    /* 1. Built-in languages */
    size_t builtin_n = ctr_i18n_lang_count();
    for (size_t i = 0u; i < builtin_n && count < max_codes; ++i) {
        char norm[CTR_I18N_CODE_MAX];
        ctr_i18n_normalize_code(ctr_i18n_lang_code(i), norm, sizeof(norm));
        insert_unique_code(out_codes, &count, max_codes, norm);
    }

    /* 2. Scan {override_dir}/<lang>.json for community language packs */
#if CTR_I18N_HAS_DIRENT
    const char* dir_path = ctr_i18n_override_dir();
    if (dir_path && dir_path[0] != '\0') {
        DIR* dp = opendir(dir_path);
        if (dp) {
            struct dirent* ent = NULL;
            while ((ent = readdir(dp)) != NULL && count < max_codes) {
                const char* name = ent->d_name;
                if (!name || name[0] == '.') {
                    continue;
                }
                size_t nlen = strlen(name);
                if (nlen <= 5u || strcmp(name + nlen - 5u, ".json") != 0) {
                    continue;
                }
                size_t stem_len = nlen - 5u;
                if (stem_len == 0u || stem_len >= CTR_I18N_CODE_MAX) {
                    continue;
                }
                char stem[CTR_I18N_CODE_MAX];
                memcpy(stem, name, stem_len);
                stem[stem_len] = '\0';

                char norm[CTR_I18N_CODE_MAX];
                if (!is_valid_bcp47_stem(stem, norm, sizeof(norm))) {
                    continue;
                }
                insert_unique_code(out_codes, &count, max_codes, norm);
            }
            closedir(dp);
        }
    }
#endif

    /* 3. Deterministic lexicographical sort (insertion sort, zero malloc) */
    for (size_t i = 1u; i < count; ++i) {
        char key[CTR_I18N_CODE_MAX];
        memcpy(key, out_codes[i], CTR_I18N_CODE_MAX);
        size_t j = i;
        while (j > 0u && strcmp(out_codes[j - 1u], key) > 0) {
            memcpy(out_codes[j], out_codes[j - 1u], CTR_I18N_CODE_MAX);
            --j;
        }
        memcpy(out_codes[j], key, CTR_I18N_CODE_MAX);
    }

    return count;
}
