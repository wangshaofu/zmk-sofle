# SPDX-License-Identifier: MIT
if(NOT CONFIG_SHIELD_SOFLE_VCOM OR CONFIG_ZMK_SETTINGS_RESET_ON_START)
  return()
endif()
# Change the input to the existing ZMK debounce algorithm, no Zephyr/ZMK source edits.
zephyr_link_libraries(-Wl,--wrap=zmk_debounce_update)
target_sources(app PRIVATE ${CMAKE_CURRENT_LIST_DIR}/mode.c ${CMAKE_CURRENT_LIST_DIR}/sync.c)
if(CONFIG_ZMK_SPLIT_ROLE_CENTRAL)
  target_sources(app PRIVATE ${CMAKE_CURRENT_LIST_DIR}/badge.c)
endif()
