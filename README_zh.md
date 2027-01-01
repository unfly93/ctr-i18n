# ctr-i18n

[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
[![C11 / C++17](https://img.shields.io/badge/Standard-C11%20%2F%20C%2B%2B17-brightgreen.svg)](#架构分层)
[![Platform: Nintendo 3DS](https://img.shields.io/badge/Platform-Nintendo%203DS-red.svg)](#示例与测试)
[![Zero Dependencies](https://img.shields.io/badge/Dependencies-Zero-success.svg)](#核心特性)
[![CI](https://github.com/unfly93/ctr-i18n/actions/workflows/i18n-check.yml/badge.svg)](https://github.com/unfly93/ctr-i18n/actions/workflows/i18n-check.yml)

**面向 Nintendo 3DS 自制软件的轻量、零 UI 耦合、零动态内存碎片 C11 多语言（i18n）开源库。**

[English](README.md) | [简体中文](README_zh.md) | [更新日志](CHANGELOG.md)

---

## 为什么做 `ctr-i18n`？

给 3DS 自制软件做多语言，几乎每个项目都会踩同样的四个坑：

1. **UI 前端五花八门**：`citro2d`、`consoleInit`、`SDL2`、`ImGui` 各自为战，强耦合 UI 的多语言模块难以复用。
2. **社区翻译导致 ARM11 崩溃**：社区 JSON 里哪怕少写/错序一个 `%s`/`%d` 或混用 32/64 位整数 `%ld`/`%lld`，在 3DS 实机调用 `snprintf()` 时就会直接 Data Abort 崩溃。
3. **跨区系统字库误判陷阱**：日/美/欧版 3DS 共享字库内置了 JIS X 0208 汉字（包含 `中`、`个`、`体`、`台`），用这些字探测简繁中文会导致误判缺字、满屏方块。
4. **全量 CJK `.bcfnt` 体积爆炸**：一套全量中文字库动辄 4–8 MB，远远超过轻量 `.3dsx`/`.cia` 本体大小。

`ctr-i18n` 通过 **3 个可自由裁剪的轻量层 + 1 个纯标准库 Python 代码生成器** 一次性解决上述痛点，5 分钟即可接入。

---

## 核心特性

- **零 UI 耦合 & C++ 原生兼容**：兼容 `citro2d`、`consoleInit`、`SDL2`、`ImGui` 或任意 C/C++ 自研渲染器；全套头文件与生成 ID 头文件均带 `extern "C"` 护卫（已通过 `g++ -std=c++17` 链接冒烟测试）。
- **三层按需裁剪**：Core 层 100% 纯 ISO C11（支持 PC 主机单测），纯控制台项目不会误编 `citro2d` 代码。
- **零第三方依赖与零堆碎片**：内置单遍流式扁平 JSON 解析器（跳过 UTF-8 BOM、支持 `\uXXXX` 与 UTF-16 代理对、拒绝 `\u0000` 与孤立代理项、极小函数栈占用），基于可配置静态池（默认 32 KB，池满整条丢弃绝不截断 UTF-8）。
- **O(1) 查表与零启动 I/O**：构建期由纯 Python 3 标准库脚本 `tools/gen_i18n.py` 从 Crowdin / Weblate 兼容的扁平 JSON 生成独立 C11 常量表。
- **SD 卡社区热覆盖、自动发现与合理降级**：
  - 支持对内置语种（如 `zh-CN`）进行部分 key 热覆盖，也支持直接投放未内置的社区语言包（如 `fr.json`、`pt-BR.json`），缺失 key 自动回退英文；
  - 支持 BCP-47 一级区域降级（`fr-CA -> fr`、`es-MX -> es`、`zh-HK -> zh-TW`），但 **严禁** `zh-CN` 与 `zh-TW` 跨简繁静默降级；
  - Layer 2 提供 `ctr_i18n_list_available()` 合并扫描内置语种与 SD 卡 `.json` 包（去重、过滤非法文件名、字典序排序），可直接驱动设置页语言列表。
- **构建期 + 运行时双重 `printf` 防崩溃校验**：`tools/gen_i18n.py` 与 `ctr_i18n_load_override()` 执行完全一致的 ARM32 占位符校验，CI 门禁与实机 SD 卡热加载双重兜底。
- **智能 `citro2d` 字库探测 + 多级回退链 + `--emit-charset`**：按主机真实区域探测缺字，并支持 `SD 卡全量字库 -> RomFS 精简子集字库 -> 系统字库` 自动闭环。

---

## 架构分层

```text
+-------------------------------------------------------------------+
|  你的 3DS 自制软件（citro2d / consoleInit / SDL2 / ImGui / C++）    |
+-------------------------------------------------------------------+
          |                       |                        |
          v                       v                        v
+-------------------+   +---------------------+   +-----------------+
| Layer 1: Core     |   | Layer 2: 3DS 系统层  |   | Layer 3: c2d    |
| (纯 ISO C11)      |   | (可选，依赖 libctru) |   | (可选，citro2d) |
|-------------------|   |---------------------|   |-----------------|
| include/ctr_i18n.h|   | ctr_i18n_3ds.h      |   | ctr_i18n_c2d.h  |
| src/core/         |   | src/3ds/            |   | src/c2d/        |
| - O(1) 查表       |   | - CFGU 系统语言读取  |   | - 主机区域字库   |
| - 流式 JSON 解析   |   | - BCP-47 解析       |   | - 独有字符探测   |
| - 运行时占位符校验 |   | - SD 卡语言包扫描   |   | - 多级回退链     |
+-------------------+   +---------------------+   +-----------------+
          ^
          |  构建期代码生成 & CI PR 门禁
+-------------------------------------------------------------------+
| tools/gen_i18n.py  (locales/*.json -> ids.h + data.c + charset)   |
+-------------------------------------------------------------------+
```

| 层级 | 文件 | 依赖 | `ctr_i18n.mk` / CMake 开关 |
| --- | --- | --- | --- |
| **1. Core 层** | `include/ctr_i18n.h`<br>`src/core/ctr_i18n.c` | 纯 ISO C11 标准库 | 始终启用 |
| **2. 3DS 系统层** | `include/ctr_i18n_3ds.h`<br>`src/3ds/ctr_i18n_3ds.c` | `libctru` | `CTR_I18N_ENABLE_3DS`（Make 默认 `1`） |
| **3. citro2d 字库层** | `include/ctr_i18n_c2d.h`<br>`src/c2d/ctr_i18n_c2d.c` | `citro2d` | `CTR_I18N_ENABLE_C2D`（Make 默认 `0`） |

---

## 3 步快速接入

### 第 1 步：准备 `locales/*.json`

采用 Crowdin / Weblate 兼容的扁平 JSON 格式，以 `en.json` 作为回退基准：

```json
{
  "LANG_NATIVE_NAME": "English",
  "TITLE": "My 3DS Homebrew",
  "STATUS": "Loaded %u%% (%03lX)",
  "BOUND": "Bound %s to slot %d"
}
```

> **推荐约定**：在 JSON 中保留一个 `LANG_NATIVE_NAME` 键存放原生语言名（如 `"English"`、`"简体中文"`、`"繁體中文"`、`"日本語"`），这样设置页无需在 C 代码里硬编码语种名，连社区新增的 SD 卡语言包也能直接显示人类可读名称。

### 第 2 步：接入 `ctr_i18n.mk`（或 `CMakeLists.txt`）

**Makefile（`devkitARM`）**：

```makefile
CTR_I18N_DIR        := third_party/ctr-i18n
CTR_I18N_ENABLE_3DS := 1
CTR_I18N_ENABLE_C2D := 1   # 纯 consoleInit / SDL2 / ImGui 项目设为 0
include $(CTR_I18N_DIR)/ctr_i18n.mk

CFLAGS += $(CTR_I18N_INCLUDES) -I$(BUILD_DIR)

all: $(BUILD_DIR)/$(TARGET).3dsx

# 注意放在默认目标 all: 之后，内置语种顺序用空格分隔
$(eval $(call ctr_i18n_codegen,locales,$(BUILD_DIR)/app_i18n_ids.h,$(BUILD_DIR)/app_i18n_data.c,APP_STR_,en zh-CN ja,g_app_i18n_table))
```

将 `$(CTR_I18N_SRCS)` 与生成的 `$(BUILD_DIR)/app_i18n_data.c` 加入编译目标即可。

**CMake**：

```cmake
set(CTR_I18N_ENABLE_3DS ON CACHE BOOL "" FORCE)
set(CTR_I18N_ENABLE_C2D ON CACHE BOOL "" FORCE)
set(CTR_I18N_BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/ctr-i18n)
target_link_libraries(my_3ds_app PRIVATE ctr_i18n)
```

### 第 3 步：初始化、读取系统语言并查表

```c
#include "ctr_i18n.h"
#include "ctr_i18n_3ds.h"
#include "ctr_i18n_c2d.h"
#include "app_i18n_ids.h"

/* 1. 初始化编译期语言表 + 可选 SD 卡覆盖目录 */
ctr_i18n_init(&g_app_i18n_table, "sdmc:/3ds/myapp/lang");

/* 2. 解析用户配置（传 NULL 或 "auto" 则读取 CFGU_GetSystemLanguage） */
char lang[CTR_I18N_CODE_MAX];
ctr_i18n_3ds_resolve_lang(user_cfg_lang, lang, sizeof(lang));
ctr_i18n_set_by_code(lang);

/* 3. 加载系统字库；仅在缺字时按序尝试 SD 全量字库 -> RomFS 迷你字库 */
static const char* const k_fallbacks[] = {
    "sdmc:/3ds/myapp/fonts/ui.bcfnt",
    "romfs:/fonts/ui.bcfnt"
};
C2D_Font font = ctr_i18n_c2d_load_font_chain(ctr_i18n_active_code(), k_fallbacks, 2);

/* 4. O(1) 查表 */
printf("%s\n", ctr_i18n_tr(APP_STR_TITLE));
```

---

## API 速查表

### Layer 1 — Core 层（`ctr_i18n.h`）

| 函数 | 说明 |
| --- | --- |
| `ctr_i18n_init(table, override_dir)` | 绑定生成的 `CtrI18nTable` 与可选 SD 卡覆盖目录（传 `NULL` 关闭磁盘覆盖），校验 `str_count <= CTR_I18N_MAX_STRINGS`。 |
| `ctr_i18n_set_lang(lang_index)` | 按内置语种索引切换语言，并自动尝试加载对应 SD 卡覆盖包。 |
| `ctr_i18n_set_by_code(lang_code)` | 按 BCP-47 码切换（精确匹配内置/SD 包 -> 一级区域降级，严禁 `zh-CN <-> zh-TW` 互降）；失败保持原状态不变。 |
| `ctr_i18n_next_lang()` | 循环切换到下一个内置语种并返回新索引。 |
| `ctr_i18n_active_code()` | 获取当前生效的 BCP-47 语言码（可能为社区包如 `"fr"` / `"pt-BR"`）。 |
| `ctr_i18n_tr(id)` | O(1) 查表：SD 热覆盖 -> 当前内置 -> 回退语言（`en`）-> `""`。 |
| `ctr_i18n_load_override(lang_code)` | 加载 `{override_dir}/{lang_code}.json`（内置路径穿越拦截与运行时 `printf` 校验）。 |
| `ctr_i18n_load_override_mem(json, len)` | 直接从内存缓冲区加载扁平 JSON 覆盖包（自动跳过 UTF-8 BOM）。 |
| `ctr_i18n_normalize_code(raw, out, cap)` | 归一化别名（`ZH`/`zh_cn`/`zh-Hans` -> `zh-CN`、`JP` -> `ja`）与合法社区 BCP-47 码（`pt_br` -> `pt-BR`）。 |
| `ctr_i18n_fmt_compatible(ref, cand)` | 校验两条格式字符串的 ARM32 `printf` 占位符参数签名是否一致。 |

**编译期裁剪宏**（通过 `-D...` 覆盖）：

| 宏 | 默认值 | 用途 |
| --- | --- | --- |
| `CTR_I18N_MAX_STRINGS` | `512u` | 静态覆盖指针表最大 key 数 |
| `CTR_I18N_OVERRIDE_POOL_SIZE` | `32768u` | SD 覆盖字符串静态池大小（字节，零 `malloc`） |
| `CTR_I18N_MAX_OVERRIDE_FILE_SIZE` | `262144u` | SD 卡单个 JSON 文件读取上限（字节） |
| `CTR_I18N_CODE_MAX` | `16u` | 语言码缓冲区最大长度 |
| `CTR_I18N_DIR_MAX` | `256u` | 覆盖目录路径最大长度 |

### Layer 2 — 3DS 系统层（`ctr_i18n_3ds.h`）

| 函数 | 说明 |
| --- | --- |
| `ctr_i18n_3ds_lang_from_cfg(cfg_lang)` | 纯映射函数：将 `CFG_Language`（`0..11`）转为标准 BCP-47 码，未知回退 `"en"`。 |
| `ctr_i18n_3ds_system_lang()` | 读取 `CFGU_GetSystemLanguage()`（内部安全管理 `cfguInit`/`cfguExit` 引用计数）。 |
| `ctr_i18n_3ds_resolve_lang(override, buf, cap)` | 用户覆盖非空且非 `"auto"` 时优先归一化返回，否则读取系统语言。 |
| `ctr_i18n_list_available(out_codes, max)` | 合并内置语种与 `{override_dir}/*.json`（兼容大小写扩展名、去重、过滤非法文件名、字典序排序）。 |

### Layer 3 — `citro2d` 智能字库层（`ctr_i18n_c2d.h`）

| 函数 | 说明 |
| --- | --- |
| `ctr_i18n_c2d_font_supports_lang(font, code)` | 严格 AND 逻辑探针，同时校验 `alterCharIndex` 与 `0xFFFF`。 |
| `ctr_i18n_c2d_load_font_chain_ex(code, paths, n, &fb_idx)` | 先按主机真实区域加载系统字库（失败退 `CFG_REGION_USA`），探测缺字后再按序加载回退路径，并通过 `fb_idx` 返回实际命中来源（`-1` = 系统字库，`0..n-1` = 命中的回退路径下标）。 |
| `ctr_i18n_c2d_load_font_chain(code, paths, n)` | `ctr_i18n_c2d_load_font_chain_ex()` 的便捷封装（不关心来源下标时使用）。 |
| `ctr_i18n_c2d_load_font(code, path)` | 单路径便捷封装。 |

---

## `printf` 占位符安全策略（构建期与运行时统一）

`tools/gen_i18n.py` 与 `ctr_i18n_load_override()` 执行完全一致的 ARM32 安全规则：

- `%%` 视为字面 `%`（0 参数）；放行纯数字宽度/精度差异（如 `%03lX` 与 `%X`、`%.2f` 与 `%.1f`）。
- 精确跟踪动态宽度/精度 `*` 消耗的 `INT32` 参数。
- 严格区分 ARM32 32 位整数（`%d`/`%ld`/`%zu`）与 64 位整数（`%lld`/`%llu`），并严格区分 `%s` 与 `%p`。
- 禁止 `%n` 与任意非法/未闭合 `%` 格式符。
- **统一支持 POSIX 位置参数（`%1$s`、`%2$d`、`*1$`）按槽位比对**（已确认 devkitARM newlib 开启 `_WANT_IO_POS_ARGS 1`），方便日/中/德等语种自然调整语序；混用位置与顺序参数、跳过槽位（如无 `%1$` 仅写 `%2$s`）或同槽位类型冲突一律拒绝。

---

## 智能字库探测与超迷你 RomFS 子集字库

日/美/欧版 3DS 共享字库包含 `中`、`个`、`体`、`台` 等 JIS X 0208 汉字，用它们探测会导致误判。`ctr_i18n_c2d_font_supports_lang()` 采用严格**全部命中（AND）**探针，并同时比对 `C2D_FontGetInfo(font)->alterCharIndex` 与 `0xFFFF`：

| 语言 | 探针字符 |
| --- | --- |
| `zh-CN` | `设`（`U+8BBE`）、`这`（`U+8FD9`）、`们`（`U+4EEC`）—— 严格避开 JIS X 0208 |
| `zh-TW` | `嗎`（`U+55CE`）、`們`（`U+5011`）、`幫`（`U+5E6B`）、`檔`（`U+6A94`） |
| `ko` | `한`（`U+D55C`）、`글`（`U+AE00`）、`설`（`U+C124`） |
| `ja` | `あ`（`U+3042`）、`の`（`U+306E`）、`ン`（`U+30F3`） |
| `ru` | `Д`（`U+0414`）、`Ж`（`U+0416`）、`Я`（`U+042F`） |

### 配合 `--emit-charset` 裁剪迷你 RomFS 回退字库

```bash
python3 tools/gen_i18n.py --locales-dir locales --check --emit-charset build/charset.txt
```

将输出的 `build/charset.txt`（已包含 ASCII `0x20–0x7E` 与所有 `locales/*.json` 中出现的去重字符）喂给 `mkbcfnt` 即可裁出几十至两百 KB 的迷你 RomFS 字库，配合 `ctr_i18n_c2d_load_font_chain()` 实现三级加载：

1. 主机原生系统字库（同区主机零额外内存占用）
2. `sdmc:/3ds/myapp/fonts/ui.bcfnt`（玩家可选放入的全量字库，覆盖社区语言包）
3. `romfs:/fonts/ui.bcfnt`（随包打包的超迷你子集字库）

> **`citro2d` 热切语言防踩坑**：运行时重载字库前，务必先执行 `C2D_TextBufClear(tbuf)` 再 `C2D_FontFree(old_font)`，防止旧 `C2D_Text` 持有已释放字库的悬垂贴图指针，随后用新字库重新解析文本。完整示范见 [examples/citro2d_minimal/source/main.c](examples/citro2d_minimal/source/main.c)。

---

## 社区翻译与 CI 自动门禁

直接将 [crowdin.yml](crowdin.yml) 与 [.github/workflows/i18n-check.yml](.github/workflows/i18n-check.yml) 复制到你的项目根目录，即可为所有社区翻译 PR 开启自动校验：

```bash
python3 tools/gen_i18n.py --locales-dir locales --check
```

社区译者无需重新编译，只需将 `{lang_code}.json` 放进 SD 卡覆盖目录（例如 `sdmc:/3ds/myapp/lang/fr.json`）即可直接在 3DS 实机上热重载验证效果。

---

## 示例与测试

| 示例 | 启用层级 | 演示内容 |
| --- | --- | --- |
| [examples/console_minimal](examples/console_minimal) | Core + 3DS | 纯 `libctru` `consoleInit`，零 `citro2d` 依赖，`SELECT` 切换 `en` / `fr` / `es` |
| [examples/citro2d_minimal](examples/citro2d_minimal) | Core + 3DS + `citro2d` | `SELECT` 切换 `en` / `zh-CN` / `zh-TW` / `ja`，完整示范安全热重载字库与 SD/RomFS 多级回退链 |

```bash
# 运行多语言占位符校验、主机 C11 单测、C++17 链接冒烟测试与 gen_i18n.py 单测
make test

# 交叉编译全部 Nintendo 3DS 示例（需安装 devkitARM + libctru + citro2d）
make examples
```

---

## 开源协议

MIT License — Copyright (c) 2026 unfly93，详见 [LICENSE](LICENSE)。
