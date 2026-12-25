// Rev D glue between the Bluetooth host (esp32-bt), km_core and the two-host BLE peripheral (hogp).
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#define KM_PC_PAIR_SECONDS 120  // Right Ctrl + P, the button, console P: how long a new PC may pair

esp_err_t km_glue_init(void);   // after bt_gap_init(), before bt_hid_init()
void km_glue_lock(void);        // wrap any km_core_* call made outside km_glue.c
void km_glue_unlock(void);
uint8_t km_glue_bt_state(void); // km_bt_state_t of the keyboard/mouse side
bool km_glue_cmd(const char *line);  // per-PC profile, speed, screen, wheel (main.c help)
void km_glue_setup(int pc, const char *line);  // a line from the setup page or Mac helper: os, screen, other, speed, helper
void km_glue_pc_down(int pc);                  // that PC's link dropped (pclink)
void km_glue_print(void);            // per-PC setup and mouse report gaps
void km_glue_signal_print(void);     // the last minute's keyboard and mouse signal
void km_glue_open_setup(void);       // Right Ctrl + S: type the setup page address into the active PC
