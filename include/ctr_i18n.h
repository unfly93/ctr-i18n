/*
 * ctr-i18n -- Lightweight, UI-agnostic i18n library for Nintendo 3DS homebrew
 * Copyright (c) 2026 unfly93
 * SPDX-License-Identifier: MIT
 */

#ifndef CTR_I18N_H
#define CTR_I18N_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Maximum number of string keys supported in the static override pointer table. */
#ifndef CTR_I18N_MAX_STRINGS
#define CTR_I18N_MAX_STRINGS 512u
#endif

/** Size in bytes of the static string pool for SD card JSON overrides (zero malloc). */
#ifndef CTR_I18N_OVERRIDE_POOL_SIZE
#define CTR_I18N_OVERRIDE_POOL_SIZE 32768u
#endif

/** Hard cap on override JSON file size read from disk (prevents runaway I/O). */
#ifndef CTR_I18N_MAX_OVERRIDE_FILE_SIZE
#define CTR_I18N_MAX_OVERRIDE_FILE_SIZE 262144u
#endif

/** Maximum length (including NUL) of a normalized BCP-47 language code. */
#ifndef CTR_I18N_CODE_MAX
#define CTR_I18N_CODE_MAX 16u
#endif

/** Maximum length (including NUL) of the override directory path. */
#ifndef CTR_I18N_DIR_MAX
#define CTR_I18N_DIR_MAX 256u
#endif

/**
 * Compile-time generated language table descriptor (produced by tools/gen_i18n.py).
 */
typedef struct {
    size_t                    lang_count;          /**< Number of built-in languages. */
    size_t                    str_count;           /**< Number of string keys (<= CTR_I18N_MAX_STRINGS). */
    size_t                    fallback_lang_index; /**< Index of fallback language (typically "en"). */
    const char* const*        lang_codes;          /**< Array [lang_count] of BCP-47 codes. */
    const char* const*        keys;                /**< Array [str_count] of JSON key strings. */
    const char* const* const* tables;              /**< Array [lang_count] of [str_count] strings. */
} CtrI18nTable;

/**
 * Initialize the i18n engine with a built-in table and optional SD override directory.
 *
 * @param table        Generated CtrI18nTable descriptor (must remain valid for program lifetime).
 * @param override_dir Optional directory containing "{lang_code}.json" override packs, or NULL.
 * @return true on success; false if table is invalid or str_count > CTR_I18N_MAX_STRINGS.
 */
bool ctr_i18n_init(const CtrI18nTable* table, const char* override_dir);

/**
 * Update the override directory after initialization (NULL or "" disables disk overrides).
 */
void ctr_i18n_set_override_dir(const char* override_dir);

/**
 * Return the currently configured override directory, or "" if disabled.
 */
const char* ctr_i18n_override_dir(void);

/**
 * Switch active language by built-in language index [0, lang_count).
 * Automatically attempts to load "{override_dir}/{lang_code}.json" if configured.
 */
bool ctr_i18n_set_lang(size_t lang_index);

/** Return the currently active built-in language index (fallback index when using community pack). */
size_t ctr_i18n_get_lang(void);

/** Return the number of built-in languages, or 0 if uninitialized. */
size_t ctr_i18n_lang_count(void);

/** Return the BCP-47 code for a built-in language index, or "en" if out of bounds. */
const char* ctr_i18n_lang_code(size_t lang_index);

/**
 * Switch active language by BCP-47 code (case-insensitive, aliases normalized).
 * - First tries an exact match against built-in languages and "{override_dir}/{code}.json".
 * - If not found and the code has a region/script subtag (e.g. "fr-CA", "es-MX", "pt-BR"),
 *   falls back to its primary subtag ("fr", "es", "pt"), EXCEPT "zh-CN" and "zh-TW" never
 *   silently cross-downgrade across Simplified/Traditional Chinese ("zh-HK"/"zh-MO" normalize
 *   to "zh-TW" beforehand).
 * - If neither matches, returns false and preserves the previously active language & overrides.
 */
bool ctr_i18n_set_by_code(const char* lang_code);

/**
 * Cycle to the next built-in language (wrapping around) and return the new language index.
 */
size_t ctr_i18n_next_lang(void);

/**
 * Return the currently active BCP-47 language code (may be a community pack code such as "fr").
 */
const char* ctr_i18n_active_code(void);

/**
 * O(1) string lookup: runtime override -> active built-in -> fallback built-in -> "".
 */
const char* ctr_i18n_tr(uint32_t id);

/**
 * Load a JSON override pack from "{override_dir}/{lang_code}.json".
 * Rejects path traversal, invalid JSON escapes (\u0000, lone surrogates), and
 * entries whose printf placeholders do not match the fallback language.
 *
 * @return Number of string entries successfully overridden (0 on miss or error).
 */
size_t ctr_i18n_load_override(const char* lang_code);

/**
 * Load a JSON override pack directly from an in-memory UTF-8 buffer (optional UTF-8 BOM skipped).
 *
 * @return Number of string entries successfully overridden (0 on error or empty).
 */
size_t ctr_i18n_load_override_mem(const char* json, size_t len);

/**
 * Normalize a raw language code into a canonical BCP-47 code.
 * - Known 3DS/common aliases are canonicalized (e.g. "ZH", "zh_cn", "zh-Hans" -> "zh-CN";
 *   "TW", "zh_tw", "zh-Hant" -> "zh-TW"; "JP", "ja-JP" -> "ja").
 * - Valid custom BCP-47 community codes (e.g. "pl", "uk", "pt_br" -> "pt-BR") are preserved.
 * - NULL, empty, malformed, or path-traversal strings safely fall back to "en".
 *
 * @param raw_code Input language code string.
 * @param out      Caller output buffer (recommended size >= CTR_I18N_CODE_MAX).
 * @param out_cap  Capacity of out in bytes.
 * @return Pointer to out (or static "en" if out is NULL / out_cap < 3).
 */
const char* ctr_i18n_normalize_code(const char* raw_code, char* out, size_t out_cap);

/**
 * Verify that two printf format strings have compatible argument counts and ARM32 ABI types.
 * Supports %% escapes, * dynamic width/precision, and POSIX positional parameters (%1$s).
 * Rejects %n, malformed specifiers, mixed positional/sequential specs, and type mismatches.
 */
bool ctr_i18n_fmt_compatible(const char* reference_fmt, const char* candidate_fmt);

/**
 * Renderer-agnostic glyph-availability callback used by ctr_i18n_font_supports_lang_cb().
 * Return true iff the target font backend contains a real glyph (not a replacement/missing
 * glyph) for the given Unicode codepoint.
 */
typedef bool (*CtrI18nHasGlyphFn)(uint32_t codepoint, void* user_ctx);

/**
 * Return the canonical non-JIS-X-0208 probe codepoints required to verify font coverage
 * for lang_code (aliases normalized internally, e.g. "zh_cn" -> "zh-CN", "zh-HK" -> "zh-TW").
 *
 * @param lang_code      BCP-47 language code.
 * @param out_codepoints Optional output receiving a static array pointer (NULL if count == 0).
 * @return Number of probe codepoints (0 for languages requiring no special CJK/Cyrillic probe).
 */
size_t ctr_i18n_probe_codepoints(const char* lang_code, const uint32_t** out_codepoints);

/**
 * Renderer-agnostic strict AND-logic font probe for any 3DS font backend
 * (citro2d C2D_Font, ctr-font12 FNT12, ctr-xfont, or custom citro3d glyph atlases).
 *
 * @param lang_code BCP-47 language code (aliases normalized internally).
 * @param has_glyph Callback checking whether codepoint exists in the caller's font.
 * @param user_ctx  Opaque pointer forwarded to has_glyph.
 * @return true if has_glyph is non-NULL and every probe codepoint for lang_code is present
 *         (or lang_code requires no special probe); false otherwise.
 */
bool ctr_i18n_font_supports_lang_cb(const char* lang_code,
                                    CtrI18nHasGlyphFn has_glyph,
                                    void* user_ctx);

#ifdef __cplusplus
}
#endif

#endif /* CTR_I18N_H */
