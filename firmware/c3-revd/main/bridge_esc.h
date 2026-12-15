// Line-start escapes for the console bridge (pure C, host-testable).
// Typed on the USB side only: "~boot" + Enter -> BR_BOOT, "~run" + Enter -> BR_RUN.
// Anything else, including other lines starting with '~', passes through unchanged.
#pragma once
#include <stdint.h>

typedef enum { BR_PASS, BR_HOLD, BR_BOOT, BR_RUN } br_action_t;

typedef struct {
    uint8_t buf[8];   // held bytes of a line that may still become an escape
    uint8_t len;
    uint8_t midline;  // 1 = this line is not an escape candidate
    uint8_t skip_lf;  // 1 = swallow an LF right after an escape's CR
} br_state_t;

void br_init(br_state_t *s);

// Feeds one byte typed on the USB side. Writes the bytes to forward into out (at most 8) and
// their count into *n_out. BR_HOLD: byte held, nothing to forward yet. BR_BOOT / BR_RUN: the
// escape line was consumed, nothing is forwarded.
br_action_t br_feed(br_state_t *s, uint8_t c, uint8_t *out, int *n_out);
