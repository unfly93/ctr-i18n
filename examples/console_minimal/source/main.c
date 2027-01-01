/*
 * ctr-i18n consoleInit minimal example (libctru only, zero citro2d dependency)
 * Copyright (c) 2026 unfly93
 * SPDX-License-Identifier: MIT
 */

#include <3ds.h>
#include <stdio.h>

#include "ctr_i18n.h"
#include "ctr_i18n_3ds.h"
#include "app_i18n_ids.h"

static void redraw_console(const char* sys_lang, unsigned int counter) {
    consoleClear();
    printf("========================================\n");
    printf("%s\n", ctr_i18n_tr(APP_STR_TITLE));
    printf("========================================\n\n");
    printf(ctr_i18n_tr(APP_STR_LANG_INFO),
           ctr_i18n_tr(APP_STR_LANG_NATIVE_NAME),
           ctr_i18n_active_code(),
           sys_lang);
    printf("\n\n%s\n\n", ctr_i18n_tr(APP_STR_GREETING));
    printf(ctr_i18n_tr(APP_STR_COUNTER_FMT), counter, (unsigned long)counter);
    printf("\n\n----------------------------------------\n");
    printf("%s\n", ctr_i18n_tr(APP_STR_HINT_KEYS));
    printf("%s\n", ctr_i18n_tr(APP_STR_HINT_OVERRIDE));
}

int main(void) {
    gfxInitDefault();
    consoleInit(GFX_TOP, NULL);

    /* 1. Initialize i18n with compile-time table + optional SD card override directory */
    ctr_i18n_init(&g_console_i18n_table, "sdmc:/3ds/ctr-i18n-demo/lang");

    /* 2. Detect 3DS system language and apply it (falls back to "en" if not built-in or on SD) */
    char resolved[CTR_I18N_CODE_MAX];
    const char* sys_lang = ctr_i18n_3ds_resolve_lang(NULL, resolved, sizeof(resolved));
    (void)ctr_i18n_set_by_code(sys_lang);

    unsigned int counter = 0u;
    redraw_console(sys_lang, counter);

    while (aptMainLoop()) {
        hidScanInput();
        u32 kDown = hidKeysDown();

        if (kDown & KEY_START) {
            break;
        }
        if (kDown & KEY_SELECT) {
            (void)ctr_i18n_next_lang();
            redraw_console(sys_lang, counter);
        }
        if (kDown & KEY_A) {
            counter++;
            redraw_console(sys_lang, counter);
        }

        gfxFlushBuffers();
        gfxSwapBuffers();
        gspWaitForVBlank();
    }

    gfxExit();
    return 0;
}
