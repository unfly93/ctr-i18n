/*
 * ctr-i18n -- Optional citro2d smart font loader with glyph probing
 * Copyright (c) 2026 unfly93
 * SPDX-License-Identifier: MIT
 */

#ifndef CTR_I18N_C2D_H
#define CTR_I18N_C2D_H

#include <stdbool.h>
#include <stddef.h>
#include <citro2d.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Probe whether a loaded C2D_Font contains all language-unique glyphs required for lang_code.
 *
 * Uses strict AND-logic probing with codepoints outside JIS X 0208 where needed
 * (e.g. zh-CN probes U+8BBE/U+8FD9/U+4EEC; zh-TW probes U+55CE/U+5011/U+5E6B/U+6A94)
 * and checks each glyph index against both alterCharIndex and 0xFFFF.
 *
 * @param font      Loaded C2D_Font handle.
 * @param lang_code BCP-47 language code (aliases normalized internally).
 * @return true if all probe codepoints exist in font (or lang_code needs no special probe).
 */
bool ctr_i18n_c2d_font_supports_lang(C2D_Font font, const char* lang_code);

/**
 * Load the best available C2D_Font for lang_code using a prioritized fallback font chain.
 *
 * Loading strategy:
 * 1. Reads the console's actual region via CFGU_SecureInfoGetRegion() and calls
 *    C2D_FontLoadSystem(reg); if that fails, falls back to C2D_FontLoadSystem(CFG_REGION_USA).
 * 2. Probes glyph support via ctr_i18n_c2d_font_supports_lang(sys_font, lang_code).
 * 3. If glyphs are missing, walks fallback_paths[0..path_count-1] in order (e.g. SD card full
 *    font -> RomFS compact subset font) and returns the first C2D_FontLoad() that succeeds
 *    (freeing sys_font).
 * 4. If no fallback file loads, safely retains and returns sys_font without crashing.
 *
 * Caller owns the returned C2D_Font and must release it with C2D_FontFree()
 * (after clearing any C2D_TextBuf referencing the old font).
 */
C2D_Font ctr_i18n_c2d_load_font_chain(const char* lang_code,
                                      const char* const* fallback_paths,
                                      size_t path_count);

/**
 * Convenience single-path wrapper around ctr_i18n_c2d_load_font_chain().
 */
C2D_Font ctr_i18n_c2d_load_font(const char* lang_code, const char* fallback_bcfnt_path);

#ifdef __cplusplus
}
#endif

#endif /* CTR_I18N_C2D_H */
