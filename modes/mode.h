/* SPDX-License-Identifier: MIT */
#pragma once
#include <stdbool.h>
#include <stdint.h>
enum { GAMING_MS = 1, NORMAL_MS = 3 };
static inline bool valid_mode(uint8_t ms) { return ms == NORMAL_MS || ms == GAMING_MS; }
uint8_t sofle_press_ms(void);
void sofle_set_mode(uint8_t ms);
#ifdef CONFIG_ZMK_SPLIT_ROLE_CENTRAL
void sofle_show_mode(void);
void sofle_sync_mode(void);
bool sofle_synced(void);
#endif
