# ctr-i18n

Lightweight, UI-agnostic, zero-malloc C11 internationalization (i18n) library for Nintendo 3DS homebrew.

[简体中文](README_zh.md)

## Features

- **Zero UI coupling & C++ ready**: Works with `citro2d`, `consoleInit`, `SDL2`, `ImGui`, or any custom C/C++ renderer (`extern "C"` guards across all headers and generated IDs).
- **3 modular layers**: Pick only the 1–3 `.c`/`.h` files you need.
- **Zero third-party dependencies & zero heap fragmentation**: Self-contained single-pass streaming flat-JSON parser (UTF-8 BOM, `\uXXXX` + UTF-16 surrogate pairs, tiny stack footprint) backed by a configurable static pool (`CTR_I18N_OVERRIDE_POOL_SIZE`, default 32 KB).
- **O(1) lookup, zero startup I/O**: Compile-time string tables generated from Crowdin/Weblate-compatible flat JSON files, plus `--emit-charset` for generating ultra-compact RomFS `.bcfnt` subset fonts with `mkbcfnt`.
- **SD card community hot-overrides & discovery**:
  - Partial overrides for built-in languages (`{override_dir}/zh-CN.json`).
  - Drop-in community language packs (`{override_dir}/fr.json`, `pt-BR.json`) with automatic English fallback for missing keys, BCP-47 primary-subtag downgrade (`es-MX -> es`, `fr-CA -> fr`, while never cross-downgrading `zh-CN <-> zh-TW`), and `ctr_i18n_list_available()` to enumerate built-in + SD packs in your settings UI.
- **Build-time + runtime `printf` crash protection**: Identical format-specifier validators in `tools/gen_i18n.py` and `src/core/ctr_i18n.c` prevent ARM11 crashes caused by mismatched community translations.
- **Smart `citro2d` font probing & multi-font fallback chain**: Detects missing system font glyphs using language-unique codepoints outside JIS X 0208, then walks a prioritized fallback chain (e.g. SD full font -> RomFS compact subset font -> system font).

## Architecture

| Layer | Files | Dependencies | Purpose |
| --- | --- | --- | --- |
| **1. Core** | `include/ctr_i18n.h`<br>`src/core/ctr_i18n.c` | Pure C11 stdlib only (host PC testable) | O(1) lookup, static-pool SD JSON override, BCP-47 normalization, runtime `printf` safety |
| **2. 3DS System** *(optional)* | `include/ctr_i18n_3ds.h`<br>`src/3ds/ctr_i18n_3ds.c` | `libctru` | `CFGU_GetSystemLanguage()` -> BCP-47 resolution + `ctr_i18n_list_available()` SD pack scanner |
| **3. citro2d Font** *(optional)* | `include/ctr_i18n_c2d.h`<br>`src/c2d/ctr_i18n_c2d.c` | `citro2d` | `CFGU_SecureInfoGetRegion()` system font load + strict glyph probing + multi-font fallback chain |

## 3-Step Quick Start

### 1. Add `locales/*.json`

Create flat JSON files (Crowdin / Weblate compatible) with `en.json` as the fallback source:

```json
{
  "LANG_NATIVE_NAME": "English",
  "TITLE": "My 3DS Homebrew",
  "STATUS": "Loaded %u%% (%03lX)",
  "BOUND": "Bound %s to slot %d"
}
```

> **Tip**: Including a `LANG_NATIVE_NAME` key (e.g. `"English"`, `"简体中文"`, `"日本語"`) lets your settings menu display human-readable names even for drop-in community JSON packs without hardcoding them in C.

### 2. Wire up `ctr_i18n.mk` (or `CMakeLists.txt`)

```makefile
CTR_I18N_DIR        := third_party/ctr-i18n
CTR_I18N_ENABLE_3DS := 1
CTR_I18N_ENABLE_C2D := 1   # Set 0 for consoleInit / SDL2 / ImGui projects
include $(CTR_I18N_DIR)/ctr_i18n.mk

all: $(BUILD_DIR)/$(TARGET).3dsx

# Place AFTER your default 'all:' target (pass space-separated langs)
$(eval $(call ctr_i18n_codegen,locales,$(BUILD_DIR)/app_i18n_ids.h,$(BUILD_DIR)/app_i18n_data.c,APP_STR_,en zh-CN ja,g_app_i18n_table))
```

Compile `$(CTR_I18N_SRCS)` and `$(BUILD_DIR)/app_i18n_data.c` with `$(CTR_I18N_INCLUDES)`.

### 3. Initialize and Translate

```c
#include "ctr_i18n.h"
#include "ctr_i18n_3ds.h"
#include "ctr_i18n_c2d.h"
#include "app_i18n_ids.h"

ctr_i18n_init(&g_app_i18n_table, "sdmc:/3ds/myapp/lang");

char lang[CTR_I18N_CODE_MAX];
ctr_i18n_3ds_resolve_lang(user_cfg_lang, lang, sizeof(lang));
ctr_i18n_set_by_code(lang);

static const char* const k_fallbacks[] = {
    "sdmc:/3ds/myapp/fonts/ui.bcfnt",  /* Optional player-supplied full font */
    "romfs:/fonts/ui.bcfnt"            /* Compact subset built with --emit-charset */
};
C2D_Font font = ctr_i18n_c2d_load_font_chain(ctr_i18n_active_code(), k_fallbacks, 2);

printf("%s\n", ctr_i18n_tr(APP_STR_TITLE));
```

### Compact RomFS Font Subsetting (`--emit-charset`)

```bash
python3 tools/gen_i18n.py --locales-dir locales --check --emit-charset build/charset.txt
```

Feed `build/charset.txt` (deduplicated ASCII `0x20-0x7E` + every Unicode glyph used in your locales) into `mkbcfnt` to ship a tiny RomFS fallback font while still letting users drop a full `.bcfnt` onto the SD card via `ctr_i18n_c2d_load_font_chain()`.

## `printf` Safety Policy (Build-Time & Runtime)

Both `tools/gen_i18n.py` and `ctr_i18n_load_override()` enforce identical ARM32-safe format rules:

- `%%` is ignored as a literal percent sign.
- Pure numeric width/precision differences (e.g. `%03lX` vs `%X`, `%.2f` vs `%.1f`) are allowed.
- Dynamic `*` width/precision arguments are tracked as `INT32`.
- ARM32 32-bit integers (`%d`/`%ld`/`%zu`) are strictly distinguished from 64-bit integers (`%lld`/`%llu`).
- `%s` and `%p` are strictly distinct; `%n` and malformed/dangling `%` are forbidden.
- **POSIX positional arguments (`%1$s`, `%2$d`, `*1$`) are supported** (verified enabled via `_WANT_IO_POS_ARGS` in devkitARM newlib) using slot-based type matching, enabling natural word reordering in Japanese/Chinese/German translations. Mixing positional and sequential specifiers, leaving gaps (e.g. `%2$s` without `%1$`), or assigning conflicting types to a slot is rejected.

## Smart Font Probing (`ctr_i18n_c2d`)

Stock JPN/USA/EUR 3DS shared fonts include JIS X 0208 kanji such as `中`, `个`, `体`, and `台`, so probing those causes false positives. `ctr_i18n_c2d_font_supports_lang()` uses strict AND-logic probing with codepoints outside JIS X 0208 where applicable and checks each glyph index against both `C2D_FontGetInfo(font)->alterCharIndex` and `0xFFFF`:

- `zh-CN`: `设` (`U+8BBE`), `这` (`U+8FD9`), `们` (`U+4EEC`)
- `zh-TW`: `嗎` (`U+55CE`), `們` (`U+5011`), `幫` (`U+5E6B`), `檔` (`U+6A94`)
- `ko`: `한` (`U+D55C`), `글` (`U+AE00`), `설` (`U+C124`)
- `ja`: `あ` (`U+3042`), `の` (`U+306E`), `ン` (`U+30F3`)
- `ru`: `Д` (`U+0414`), `Ж` (`U+0416`), `Я` (`U+042F`)

`ctr_i18n_c2d_load_font()` reads the console's actual region via `CFGU_SecureInfoGetRegion()`, falls back to `CFG_REGION_USA` if system load fails, and switches to `fallback_bcfnt_path` only when glyphs are missing (retaining the system font safely if the fallback file is absent).

## Building & Testing

```bash
# Run locale checks, host C11 unit tests (-Wall -Wextra -Werror), and codegen tests
make test

# Cross-compile both Nintendo 3DS examples (requires devkitARM + libctru + citro2d)
make examples
```

See `crowdin.yml` and `.github/workflows/i18n-check.yml` for ready-to-use community translation CI templates.

## License

MIT License — Copyright (c) 2026 unfly93. See [LICENSE](LICENSE).
