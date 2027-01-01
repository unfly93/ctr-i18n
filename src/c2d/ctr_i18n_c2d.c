/*
 * ctr-i18n -- Optional citro2d smart font loader with strict glyph probing
 * Copyright (c) 2026 unfly93
 * SPDX-License-Identifier: MIT
 */

#include "ctr_i18n_c2d.h"
#include "ctr_i18n.h"

#include <3ds.h>
#include <stddef.h>
#include <string.h>

static bool font_has_all_codepoints(C2D_Font font, const u32* cps, size_t count) {
    if (!font) {
        return false;
    }
    FINF_s* finf = C2D_FontGetInfo(font);
    if (!finf) {
        return false;
    }
    int alter = (int)finf->alterCharIndex;
    for (size_t i = 0u; i < count; ++i) {
        int idx = C2D_FontGlyphIndexFromCodePoint(font, cps[i]);
        if (idx < 0 || idx == 0xFFFF || idx == alter) {
            return false;
        }
    }
    return true;
}

bool ctr_i18n_c2d_font_supports_lang(C2D_Font font, const char* lang_code) {
    if (!font) {
        return false;
    }

    char norm[CTR_I18N_CODE_MAX];
    ctr_i18n_normalize_code(lang_code, norm, sizeof(norm));

    /* Simplified Chinese: strictly outside JIS X 0208 (设 / 这 / 们) */
    if (strcmp(norm, "zh-CN") == 0) {
        static const u32 k_zh_cn[] = { 0x8BBEu, 0x8FD9u, 0x4EECu };
        return font_has_all_codepoints(font, k_zh_cn, sizeof(k_zh_cn) / sizeof(k_zh_cn[0]));
    }

    /* Traditional Chinese: 嗎 / 們 / 幫 / 檔 (AND-probed; absent on JPN/USA/EUR/CHN/KOR) */
    if (strcmp(norm, "zh-TW") == 0) {
        static const u32 k_zh_tw[] = { 0x55CEu, 0x5011u, 0x5E6Bu, 0x6A94u };
        return font_has_all_codepoints(font, k_zh_tw, sizeof(k_zh_tw) / sizeof(k_zh_tw[0]));
    }

    /* Korean Hangul: 한 / 글 / 설 */
    if (strcmp(norm, "ko") == 0) {
        static const u32 k_ko[] = { 0xD55Cu, 0xAE00u, 0xC124u };
        return font_has_all_codepoints(font, k_ko, sizeof(k_ko) / sizeof(k_ko[0]));
    }

    /* Japanese Kana: あ / の / ン */
    if (strcmp(norm, "ja") == 0) {
        static const u32 k_ja[] = { 0x3042u, 0x306Eu, 0x30F3u };
        return font_has_all_codepoints(font, k_ja, sizeof(k_ja) / sizeof(k_ja[0]));
    }

    /* Cyrillic: Д / Ж / Я */
    if (strcmp(norm, "ru") == 0) {
        static const u32 k_ru[] = { 0x0414u, 0x0416u, 0x042Fu };
        return font_has_all_codepoints(font, k_ru, sizeof(k_ru) / sizeof(k_ru[0]));
    }

    return true;
}

C2D_Font ctr_i18n_c2d_load_font_chain_ex(const char* lang_code,
                                         const char* const* fallback_paths,
                                         size_t path_count,
                                         int* out_fallback_index) {
    if (out_fallback_index) {
        *out_fallback_index = -1;
    }

    u8 sys_reg = CFG_REGION_USA;
    bool cfgu_ok = R_SUCCEEDED(cfguInit());
    if (cfgu_ok) {
        if (R_FAILED(CFGU_SecureInfoGetRegion(&sys_reg))) {
            sys_reg = CFG_REGION_USA;
        }
        cfguExit();
    }

    C2D_Font font = C2D_FontLoadSystem((CFG_Region)sys_reg);
    if (!font && sys_reg != CFG_REGION_USA) {
        font = C2D_FontLoadSystem(CFG_REGION_USA);
    }

    if (!ctr_i18n_c2d_font_supports_lang(font, lang_code) && fallback_paths && path_count > 0u) {
        for (size_t i = 0u; i < path_count; ++i) {
            const char* path = fallback_paths[i];
            if (!path || path[0] == '\0') {
                continue;
            }
            C2D_Font fallback = C2D_FontLoad(path);
            if (fallback) {
                if (font) {
                    C2D_FontFree(font);
                }
                if (out_fallback_index) {
                    *out_fallback_index = (int)i;
                }
                return fallback;
            }
        }
    }

    return font;
}

C2D_Font ctr_i18n_c2d_load_font_chain(const char* lang_code,
                                      const char* const* fallback_paths,
                                      size_t path_count) {
    return ctr_i18n_c2d_load_font_chain_ex(lang_code, fallback_paths, path_count, NULL);
}

C2D_Font ctr_i18n_c2d_load_font(const char* lang_code, const char* fallback_bcfnt_path) {
    if (!fallback_bcfnt_path || fallback_bcfnt_path[0] == '\0') {
        return ctr_i18n_c2d_load_font_chain(lang_code, NULL, 0u);
    }
    return ctr_i18n_c2d_load_font_chain(lang_code, &fallback_bcfnt_path, 1u);
}
