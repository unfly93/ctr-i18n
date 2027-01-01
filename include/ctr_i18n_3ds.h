/*
 * ctr-i18n -- Optional Nintendo 3DS system language helper (libctru)
 * Copyright (c) 2026 unfly93
 * SPDX-License-Identifier: MIT
 */

#ifndef CTR_I18N_3DS_H
#define CTR_I18N_3DS_H

#include "ctr_i18n.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Map a libctru CFG_Language numeric value (0..11) to a standard BCP-47 code.
 * Pure function with no hardware calls (unit-testable on host PC).
 * Unknown values fall back to "en".
 */
const char* ctr_i18n_3ds_lang_from_cfg(uint8_t cfg_lang);

/**
 * Read the Nintendo 3DS system language via CFGU_GetSystemLanguage() and return its BCP-47 code.
 * Safely manages cfguInit()/cfguExit() reference counting internally.
 * Falls back to "en" if CFGU fails (or when compiled outside __3DS__).
 */
const char* ctr_i18n_3ds_system_lang(void);

/**
 * Resolve the effective BCP-47 language code:
 * - If user_override is non-NULL, non-empty, and not "auto" (case-insensitive),
 *   normalizes user_override via ctr_i18n_normalize_code().
 * - Otherwise reads the 3DS system language via ctr_i18n_3ds_system_lang().
 * - Always falls back safely to "en".
 *
 * @param user_override Optional user preference from config (may be NULL or "auto").
 * @param out_buf       Destination buffer (recommended size >= CTR_I18N_CODE_MAX).
 * @param out_cap       Capacity of out_buf in bytes.
 * @return Pointer to out_buf (or static "en" if out_buf is NULL / out_cap < 3).
 */
const char* ctr_i18n_3ds_resolve_lang(const char* user_override, char* out_buf, size_t out_cap);

/**
 * List all available languages by merging built-in languages with valid "{override_dir}/<lang>.json"
 * community packs on disk/SD card. Results are deduplicated, filtered for valid BCP-47 filenames,
 * and sorted lexicographically.
 *
 * Note: Directory scanning uses POSIX <dirent.h> (available on Nintendo 3DS / Linux / macOS)
 * and is isolated here so Layer 1 (ctr_i18n.c) remains 100% pure ISO C11.
 *
 * @param out_codes Destination array of [max_codes][CTR_I18N_CODE_MAX] buffers.
 * @param max_codes Maximum number of language codes to write.
 * @return Number of language codes written to out_codes.
 */
size_t ctr_i18n_list_available(char out_codes[][CTR_I18N_CODE_MAX], size_t max_codes);

#ifdef __cplusplus
}
#endif

#endif /* CTR_I18N_3DS_H */
