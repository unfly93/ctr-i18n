/*
 * ctr-i18n -- Optional citro2d smart font loader with strict glyph probing
 * Copyright (c) 2026 unfly93
 * SPDX-License-Identifier: MIT
 */

#include "ctr_i18n_c2d.h"
#include "ctr_i18n.h"

#include <3ds.h>
#include <stddef.h>

typedef struct {
    C2D_Font font;
    int      alter_char_index;
} C2dGlyphProbeCtx;

static bool c2d_has_glyph_cb(uint32_t codepoint, void* user_ctx) {
    const C2dGlyphProbeCtx* ctx = (const C2dGlyphProbeCtx*)user_ctx;
    int idx = C2D_FontGlyphIndexFromCodePoint(ctx->font, (u32)codepoint);
    return (idx >= 0 && idx != 0xFFFF && idx != ctx->alter_char_index);
}

bool ctr_i18n_c2d_font_supports_lang(C2D_Font font, const char* lang_code) {
    if (!font) {
        return false;
    }
    FINF_s* finf = C2D_FontGetInfo(font);
    if (!finf) {
        return false;
    }
    C2dGlyphProbeCtx ctx = {
        .font             = font,
        .alter_char_index = (int)finf->alterCharIndex
    };
    return ctr_i18n_font_supports_lang_cb(lang_code, c2d_has_glyph_cb, &ctx);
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
