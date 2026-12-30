// When a Classic keyboard or mouse may use its power-saving (sniff) mode. In it the device's radio
// sleeps between check-ins, which saves its battery but makes typing and pointing lag; so only while
// nothing has come from it for a while. Pure C, host-tested (firmware/tests/test_idle.c); main.c does
// the Bluetooth part.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define IP_IDLE_MS 10000u  // no input for this long: it may save power

typedef enum { IP_ACTIVE, IP_SNIFF, IP_CHANGING } idle_mode_t;       // the link now
typedef enum { IP_NOTHING, IP_ASK_SNIFF, IP_END_SNIFF } idle_do_t;   // what to ask the controller for

typedef struct {
    bool open;
    bool held;     // a key or button is down: no reports come, but its release must not be late
    bool saving;   // may save power now
    bool asked;    // asked for sniff once since it may; a device that refuses isn't asked again
    uint32_t last; // ms of the last input
} idle_dev_t;

void idle_open(idle_dev_t *d, uint32_t now);
void idle_close(idle_dev_t *d);
bool idle_input(idle_dev_t *d, bool held, uint32_t now);         // true: it was saving power, wake it now
bool idle_tick(idle_dev_t *d, uint32_t now, uint32_t idle_ms);   // true: d->saving changed. idle_ms 0: never save
idle_do_t idle_step(idle_dev_t *d, idle_mode_t mode);                // call again until the link's mode fits
