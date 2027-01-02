# Changelog

All notable changes to `ctr-i18n` will be documented in this file.

## [1.1.0]

### Added
- **Layer 1 (`ctr_i18n`)**: Promoted the canonical non-JIS-X-0208 glyph probe table to Layer 1 Core via `ctr_i18n_probe_codepoints()` and renderer-agnostic callback `ctr_i18n_font_supports_lang_cb()`, allowing any font backend (`citro2d`, `ctr-font12`, `ctr-xfont`, custom `citro3d` atlases) to share the exact same strict AND-logic probing without depending on `citro2d`.

### Changed
- **Layer 3 (`ctr_i18n_c2d`)**: Refactored `ctr_i18n_c2d_font_supports_lang()` to delegate directly to `ctr_i18n_font_supports_lang_cb()`.

## [1.0.1]

### Added
- **Layer 3 (`ctr_i18n_c2d`)**: Added `ctr_i18n_c2d_load_font_chain_ex(lang_code, fallback_paths, path_count, out_fallback_index)` so callers can inspect whether the system font (`-1`) or a specific fallback `.bcfnt` (`0..path_count-1`) was loaded (useful for diagnostics and RomFS subset fonts). Existing `ctr_i18n_c2d_load_font_chain()` and `ctr_i18n_c2d_load_font()` remain 100% backwards-compatible wrappers.

### Changed
- **Layer 1 (`ctr_i18n`)**: Clarified strict RFC 8259 trailing-comma handling comment in `parse_override_stream()` and added a dedicated host unit test.
- **Examples**: Updated `examples/citro2d_minimal` to demonstrate `ctr_i18n_c2d_load_font_chain_ex()`.

## [1.0.0]

### Added
- **Layer 1 (`ctr_i18n`)**: Pure ISO C11, zero-malloc, UI-agnostic core engine with O(1) lookup, static-pool (32 KB default) single-pass streaming flat-JSON override loader (UTF-8 BOM, `\uXXXX` + UTF-16 surrogate pairs, rejects `\u0000` and lone surrogates), BCP-47 normalization & safe primary-subtag downgrade (blocking `zh-CN <-> zh-TW` cross-script downgrade), path-traversal protection, and runtime ARM32 `printf` placeholder validator (including POSIX `%1$s` positional args).
- **Layer 2 (`ctr_i18n_3ds`)**: Optional `libctru` helper with `CFGU_GetSystemLanguage()` -> BCP-47 mapping (`_Static_assert`-verified), user-override resolution, and `ctr_i18n_list_available()` SD card community pack discovery.
- **Layer 3 (`ctr_i18n_c2d`)**: Optional `citro2d` smart font loader with strict non-JIS-X-0208 AND-logic glyph probing (`alterCharIndex` & `0xFFFF`), console region font loading (`CFGU_SecureInfoGetRegion` -> `CFG_REGION_USA`), and prioritized multi-font fallback chain (`ctr_i18n_c2d_load_font_chain()`).
- **Build-time Codegen (`tools/gen_i18n.py`)**: Pure Python 3 stdlib generator producing `--out-ids` (`.h` with `extern "C"` guards) and standalone `--out-data` (`.c`), `--check` CI gate mode, identical ARM32 `printf` placeholder validator, and `--emit-charset` for compact RomFS `.bcfnt` subsetting.
- **Build, CI, & Examples**: `ctr_i18n.mk`, `CMakeLists.txt`, `Makefile`, `crowdin.yml`, `.github/workflows/i18n-check.yml`, `examples/console_minimal`, `examples/citro2d_minimal`, host C11 + C++17 linkage tests, and bilingual documentation (`README.md`, `README_zh.md`).
