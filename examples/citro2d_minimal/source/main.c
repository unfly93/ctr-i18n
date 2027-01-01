/*
 * ctr-i18n citro2d minimal example: SELECT cycles language + automatic smart font swap
 * Copyright (c) 2026 unfly93
 * SPDX-License-Identifier: MIT
 */

#include <3ds.h>
#include <citro2d.h>
#include <stdio.h>

#include "ctr_i18n.h"
#include "ctr_i18n_3ds.h"
#include "ctr_i18n_c2d.h"
#include "app_i18n_ids.h"

/* Prioritized fallback chain: SD card full font -> RomFS compact subset font */
static const char* const k_fallback_fonts[] = {
    "sdmc:/3ds/ctr-i18n-demo/fonts/ui.bcfnt",
    "romfs:/fonts/ui.bcfnt"
};

static void draw_line(C2D_Font font, C2D_TextBuf tbuf, const char* s,
                      float x, float y, float scale, u32 color) {
    if (!s || s[0] == '\0') {
        return;
    }
    C2D_Text txt;
    if (font) {
        C2D_TextFontParse(&txt, font, tbuf, s);
    } else {
        C2D_TextParse(&txt, tbuf, s);
    }
    C2D_TextOptimize(&txt);
    C2D_DrawText(&txt, C2D_WithColor, x, y, 0.5f, scale, scale, color);
}

/* Safe hot-reload lifecycle:
 * 1. Clear C2D_TextBuf BEFORE freeing the old C2D_Font so no cached glyph pointer dangles.
 * 2. Call C2D_FontFree() on the previous font to prevent Linear RAM leaks.
 * 3. Load the new font via ctr_i18n_c2d_load_font_chain(); subsequent frames re-parse text. */
static C2D_Font reload_smart_font(C2D_Font current, C2D_TextBuf tbuf, int* out_fb_idx) {
    if (tbuf) {
        C2D_TextBufClear(tbuf);
    }
    if (current) {
        C2D_FontFree(current);
    }
    return ctr_i18n_c2d_load_font_chain_ex(
        ctr_i18n_active_code(),
        k_fallback_fonts,
        sizeof(k_fallback_fonts) / sizeof(k_fallback_fonts[0]),
        out_fb_idx);
}

int main(void) {
    gfxInitDefault();
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
    C2D_Prepare();

    C3D_RenderTarget* top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    C2D_TextBuf tbuf = C2D_TextBufNew(2048);

    /* 1. Initialize i18n engine */
    ctr_i18n_init(&g_c2d_i18n_table, "sdmc:/3ds/ctr-i18n-demo/lang");

    /* 2. Match 3DS system language */
    char resolved[CTR_I18N_CODE_MAX];
    const char* sys_lang = ctr_i18n_3ds_resolve_lang(NULL, resolved, sizeof(resolved));
    (void)ctr_i18n_set_by_code(sys_lang);

    /* 3. Smart font load (probes system font glyphs and walks SD -> RomFS fallback chain) */
    int font_fb_idx = -1;
    C2D_Font font = reload_smart_font(NULL, tbuf, &font_fb_idx);
    bool font_ok = (font_fb_idx >= 0) || ctr_i18n_c2d_font_supports_lang(font, ctr_i18n_active_code());

    const u32 col_bg     = C2D_Color32(0x18, 0x1A, 0x20, 0xFF);
    const u32 col_title  = C2D_Color32(0xF5, 0xF5, 0xF7, 0xFF);
    const u32 col_accent = C2D_Color32(0x4F, 0xC3, 0xF7, 0xFF);
    const u32 col_ok     = C2D_Color32(0x66, 0xBB, 0x6A, 0xFF);
    const u32 col_warn   = C2D_Color32(0xFF, 0xB7, 0x4D, 0xFF);
    const u32 col_muted  = C2D_Color32(0xA0, 0xA6, 0xB4, 0xFF);

    char line_buf[128];

    while (aptMainLoop()) {
        hidScanInput();
        u32 kDown = hidKeysDown();

        if (kDown & KEY_START) {
            break;
        }
        if (kDown & KEY_SELECT) {
            (void)ctr_i18n_next_lang();
            font = reload_smart_font(font, tbuf, &font_fb_idx);
            font_ok = (font_fb_idx >= 0) || ctr_i18n_c2d_font_supports_lang(font, ctr_i18n_active_code());
        }

        C2D_TextBufClear(tbuf);
        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
        C2D_TargetClear(top, col_bg);
        C2D_SceneBegin(top);

        draw_line(font, tbuf, ctr_i18n_tr(C2D_STR_TITLE), 20.0f, 22.0f, 0.70f, col_title);

        snprintf(line_buf, sizeof(line_buf), ctr_i18n_tr(C2D_STR_LANG_LINE),
                 ctr_i18n_tr(C2D_STR_LANG_NATIVE_NAME),
                 ctr_i18n_active_code(), sys_lang);
        draw_line(font, tbuf, line_buf, 20.0f, 64.0f, 0.52f, col_accent);

        draw_line(font, tbuf, ctr_i18n_tr(C2D_STR_GREETING), 20.0f, 102.0f, 0.52f, col_title);

        draw_line(font, tbuf,
                  ctr_i18n_tr(font_ok ? C2D_STR_FONT_STATUS_OK : C2D_STR_FONT_STATUS_MISS),
                  20.0f, 138.0f, 0.45f, font_ok ? col_ok : col_warn);

        draw_line(font, tbuf, ctr_i18n_tr(C2D_STR_HINT_KEYS), 20.0f, 204.0f, 0.48f, col_muted);

        C3D_FrameEnd(0);
    }

    C2D_TextBufClear(tbuf);
    if (font) {
        C2D_FontFree(font);
    }
    C2D_TextBufDelete(tbuf);
    C2D_Fini();
    C3D_Fini();
    gfxExit();
    return 0;
}
