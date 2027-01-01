# ctr-i18n

面向 Nintendo 3DS 自制软件的轻量、零 UI 耦合、零动态内存碎片 C11 多语言（i18n）开源库。

[English](README.md)

## 核心特性

- **零 UI 耦合 & C++ 原生兼容**：兼容 `citro2d`、`consoleInit`、`SDL2`、`ImGui` 或任意 C/C++ 自研渲染器（全套头文件与生成 ID 头文件均带 `extern "C"` 护卫）。
- **三层按需裁剪**：按项目实际需求任选 1~3 个模块，纯控制台项目绝不引入 `citro2d` 依赖，Core 层保持 100% 纯 ISO C11。
- **零第三方依赖与零堆碎片**：内置单遍流式扁平 JSON 解析器（自动跳过 UTF-8 BOM、支持 `\uXXXX` 与 UTF-16 代理对、拒绝 `\u0000` 与孤立代理项、极小函数栈占用），底层采用可配置静态池（`CTR_I18N_OVERRIDE_POOL_SIZE`，默认 32 KB，池满整条丢弃不截断 UTF-8）。
- **O(1) 查表、零启动 I/O 与迷你字库裁剪**：构建期由 `tools/gen_i18n.py` 生成独立 C11 常量表，并支持 `--emit-charset` 导出全量去重字符集，配合 `mkbcfnt` 裁出几十 KB 的超迷你 RomFS 回退字库。
- **SD 卡社区热覆盖、自动发现与合理降级**：
  - 支持对内置语言（如 `zh-CN`）进行部分 key 热覆盖，以及直接加载社区语言包（如 `fr.json`、`pt-BR.json`）且缺失 key 自动回退英文；
  - 支持 BCP-47 一级区域降级（如 `fr-CA -> fr`、`es-MX -> es`、`zh-HK -> zh-TW`，但 `zh-CN` 与 `zh-TW` 严禁跨简繁静默降级）；
  - Layer 2 提供 `ctr_i18n_list_available()` 合并扫描内置语种与 SD 卡 `{override_dir}/*.json`（去重、过滤、排序），方便设置页直接展示社区语言包。
- **构建期 + 运行时双重 `printf` 防崩溃校验**：`gen_i18n.py` 与 `src/core/ctr_i18n.c` 共享同一套 ARM32 占位符校验规则，杜绝社区翻译错序导致的 ARM11 崩溃。
- **智能 `citro2d` 字库探测 & 多级回退链**：严格避开 JIS X 0208 共用字，按需沿 `SD 卡全量字库 -> RomFS 精简子集字库 -> 系统字库` 回退链加载，绝不崩溃。

## 三层架构

| 层级 | 文件 | 依赖 | 职责 |
| --- | --- | --- | --- |
| **1. Core 层** | `include/ctr_i18n.h`<br>`src/core/ctr_i18n.c` | 纯 C11 标准库（支持 PC 主机单测） | O(1) 查表、静态池 SD 卡 JSON 热覆盖、BCP-47 归一化、运行时 `printf` 安全校验 |
| **2. 3DS 系统层** *(可选)* | `include/ctr_i18n_3ds.h`<br>`src/3ds/ctr_i18n_3ds.c` | `libctru` | `CFGU_GetSystemLanguage()` -> BCP-47 映射 + `ctr_i18n_list_available()` SD 卡语言包扫描 |
| **3. citro2d 字库层** *(可选)* | `include/ctr_i18n_c2d.h`<br>`src/c2d/ctr_i18n_c2d.c` | `citro2d` | 读取主机真实区域加载系统字库 + 独有字符探测 + `ctr_i18n_c2d_load_font_chain()` 多级回退链 |

## 3 步快速接入

### 第 1 步：准备 `locales/*.json`

创建扁平 JSON 语言文件（兼容 Crowdin / Weblate），以 `en.json` 作为回退基准：

```json
{
  "LANG_NATIVE_NAME": "English",
  "TITLE": "My 3DS Homebrew",
  "STATUS": "Loaded %u%% (%03lX)",
  "BOUND": "Bound %s to slot %d"
}
```

> **最佳实践**：建议约定一个 `LANG_NATIVE_NAME` 键存放原生语言名（如 `"English"` / `"简体中文"` / `"日本語"`），这样即使接入社区新语言包，设置页也能直接显示人类可读的语种名，无需在 C 代码中硬编码。

### 第 2 步：接入 `ctr_i18n.mk`（或 `CMakeLists.txt`）

```makefile
CTR_I18N_DIR        := third_party/ctr-i18n
CTR_I18N_ENABLE_3DS := 1
CTR_I18N_ENABLE_C2D := 1   # 纯 consoleInit / SDL2 / ImGui 项目设为 0
include $(CTR_I18N_DIR)/ctr_i18n.mk

all: $(BUILD_DIR)/$(TARGET).3dsx

# 注意放在默认目标 all: 之后，语种顺序用空格分隔
$(eval $(call ctr_i18n_codegen,locales,$(BUILD_DIR)/app_i18n_ids.h,$(BUILD_DIR)/app_i18n_data.c,APP_STR_,en zh-CN ja,g_app_i18n_table))
```

将 `$(CTR_I18N_SRCS)` 与生成的 `$(BUILD_DIR)/app_i18n_data.c` 加入编译列表，并添加 `$(CTR_I18N_INCLUDES)` 即可。

### 第 3 步：初始化并查表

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
    "sdmc:/3ds/myapp/fonts/ui.bcfnt",  /* 玩家可选放入的 SD 卡全量字库 */
    "romfs:/fonts/ui.bcfnt"            /* 用 --emit-charset 裁出的超迷你 RomFS 子集字库 */
};
C2D_Font font = ctr_i18n_c2d_load_font_chain(ctr_i18n_active_code(), k_fallbacks, 2);

printf("%s\n", ctr_i18n_tr(APP_STR_TITLE));
```

### 裁剪超迷你 RomFS 字库（`--emit-charset`）

```bash
python3 tools/gen_i18n.py --locales-dir locales --check --emit-charset build/charset.txt
```

将输出的 `build/charset.txt`（已自动包含 ASCII `0x20-0x7E` 与所有语言文件中的去重字符）喂给 `mkbcfnt` 即可裁出几十至两百 KB 的 RomFS 回退字库，配合 `ctr_i18n_c2d_load_font_chain()` 实现“SD 卡全量 → RomFS 精简 → 系统字库”的完整闭环。

## `printf` 占位符校验策略（构建期与运行时统一）

`tools/gen_i18n.py` 与 `ctr_i18n_load_override()` 执行完全一致的校验规则：

- `%%` 视为字面百分号跳过；放行纯数字宽度/精度差异（如 `%03lX` 与 `%X`、`%.2f` 与 `%.1f`）。
- 精确识别动态宽度/精度 `*` 消耗的 `INT32` 参数。
- 严格区分 ARM32 下的 32 位整数（`%d`/`%ld`/`%zu`）与 64 位整数（`%lld`/`%llu`），并严格区分 `%s` 与 `%p`。
- 禁止 `%n` 及任何非法或未闭合的 `%` 格式符。
- **统一支持 POSIX 位置参数（`%1$s`、`%2$d`、`*1$`）按槽位比对**（已确认 devkitARM newlib 开启 `_WANT_IO_POS_ARGS`），方便日/中/德等语种自然调换语序；严禁混用位置参数与顺序参数、跳过槽位（如无 `%1$` 仅写 `%2$s`）或同一槽位冲突类型。

## 智能字库探针说明（`ctr_i18n_c2d`）

日/美/欧版 3DS 系统共享字库已包含 `中`、`个`、`体`、`台` 等 JIS X 0208 汉字，用它们探测会导致误判。`ctr_i18n_c2d_font_supports_lang()` 采用严格**全部命中（AND）**策略，并将字形索引同时与 `C2D_FontGetInfo(font)->alterCharIndex` 和 `0xFFFF` 比对：

- `zh-CN`：`设`（`0x8BBE`）、`这`（`0x8FD9`）、`们`（`0x4EEC`）
- `zh-TW`：`嗎`（`0x55CE`）、`們`（`0x5011`）、`幫`（`0x5E6B`）、`檔`（`0x6A94`）
- `ko`：`한`（`0xD55C`）、`글`（`0xAE00`）、`설`（`0xC124`）
- `ja`：`あ`（`0x3042`）、`の`（`0x306E`）、`ン`（`0x30F3`）
- `ru`：`Д`（`0x0414`）、`Ж`（`0x0416`）、`Я`（`0x042F`）

`ctr_i18n_c2d_load_font()` 先通过 `CFGU_SecureInfoGetRegion()` 读取主机真实区域并加载系统字库，失败回退 `CFG_REGION_USA`，仅在探测缺字时尝试加载 `fallback_bcfnt_path`，若回退字库不存在则安全保留系统字库返回。

## 构建与测试

```bash
# 运行多语言占位符门禁、主机 C11 单测 (-Wall -Wextra -Werror) 与代码生成测试
make test

# 交叉编译全部 3DS 示例（需安装 devkitARM + libctru + citro2d）
make examples
```

仓库内已附带 `crowdin.yml` 与 `.github/workflows/i18n-check.yml`，可直接复制到自制软件仓库开启社区翻译 PR 自动门禁。

## 开源协议

MIT License — Copyright (c) 2026 unfly93，详见 [LICENSE](LICENSE)。
