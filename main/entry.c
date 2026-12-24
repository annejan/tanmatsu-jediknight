// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
// (From tanmatsu-halflife, relicensed by its author for this port.)
//
// The app's entry point, ahead of ESP-IDF's call_start_cpu0.
//
// Before it starts an app, the AppFS bootloader maps the app's file at
// 0x40000000 to read the segment headers, then maps the segments where they
// belong (badgeteam/appfs 2.1.0, bootloader_main/appfs_flashfunctions_wrapper.c,
// mmap_and_start_app). The cache lines it read through that first mapping
// can stay valid, and the app then reads the wrong bytes there. Which line
// goes stale, and what the app keeps there, changes with every build.
//
// Here every cached line of the flash window is dropped before ESP-IDF
// starts. Lines of flash are never dirty, so nothing is lost.
#include <stdint.h>

#include "esp32p4/rom/cache.h"
#include "esp_attr.h"
#include "soc/soc.h"

// The app's file and its code and read-only data are both below 4 MB.
#define FLASH_WINDOW (4u * 1024u * 1024u)

extern void call_start_cpu0(void);

void IRAM_ATTR __attribute__((noreturn)) jkp_call_start_cpu0(void) {
    Cache_Invalidate_Addr(CACHE_MAP_MASK, SOC_IROM_LOW, FLASH_WINDOW);
    call_start_cpu0();
    __builtin_unreachable();
}
