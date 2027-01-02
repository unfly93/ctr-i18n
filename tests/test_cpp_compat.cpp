/*
 * C++17 compatibility smoke test for ctr-i18n headers and C symbol linkage
 * Copyright (c) 2026 unfly93
 * SPDX-License-Identifier: MIT
 */

#include "ctr_i18n.h"
#include "ctr_i18n_3ds.h"
#include "test_i18n_ids.h"

#include <cstdint>
#include <cstdio>
#include <cstring>

int main() {
    if (!ctr_i18n_init(&g_test_i18n_table, nullptr)) {
        std::fprintf(stderr, "C++ FAIL: ctr_i18n_init failed\n");
        return 1;
    }
    if (std::strcmp(ctr_i18n_tr(TEST_STR_TITLE), "Hello 3DS") != 0) {
        std::fprintf(stderr, "C++ FAIL: unexpected translation\n");
        return 1;
    }
    if (std::strcmp(ctr_i18n_3ds_lang_from_cfg(6u), "zh-CN") != 0) {
        std::fprintf(stderr, "C++ FAIL: ctr_i18n_3ds_lang_from_cfg mismatch\n");
        return 1;
    }
    char codes[8][CTR_I18N_CODE_MAX];
    const std::size_t n = ctr_i18n_list_available(codes, 8u);
    if (n != 3u) {
        std::fprintf(stderr, "C++ FAIL: expected 3 available langs, got %zu\n", n);
        return 1;
    }
    const std::uint32_t* probe_cps = nullptr;
    if (ctr_i18n_probe_codepoints("zh-CN", &probe_cps) != 3u || !probe_cps) {
        std::fprintf(stderr, "C++ FAIL: ctr_i18n_probe_codepoints mismatch\n");
        return 1;
    }
    auto always_true = [](std::uint32_t, void*) -> bool { return true; };
    if (!ctr_i18n_font_supports_lang_cb("zh-TW", always_true, nullptr)) {
        std::fprintf(stderr, "C++ FAIL: ctr_i18n_font_supports_lang_cb mismatch\n");
        return 1;
    }
    std::printf("CTR-I18N C++ COMPATIBILITY SMOKE TEST PASSED!\n");
    return 0;
}
