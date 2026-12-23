/* SPDX-License-Identifier: MIT */
#pragma once
#include <stdbool.h>
#include <stdint.h>
/* Keep the first firmware's stored and wireless IDs independent of the timings. */
enum { MODE_GAMING = 1, MODE_NORMAL = 3 };
static inline bool valid_mode(uint8_t id) { return id == MODE_NORMAL || id == MODE_GAMING; }
uint8_t sofle_mode_id(void);
void sofle_set_mode(uint8_t id);
#ifdef CONFIG_ZMK_SPLIT_ROLE_CENTRAL
void sofle_show_mode(void);
void sofle_sync_mode(void);
bool sofle_synced(void);
#endif
