// UART link to RP2040-A: km_proto framing, serialized TX, RX task with km_decoder.
#ifndef LINK_H
#define LINK_H

#include <stdint.h>

#include "km_proto.h"

typedef void (*link_frame_cb_t)(const km_frame_t *f);

void link_init(link_frame_cb_t on_frame);  // on_frame runs in the link RX task
void link_send(uint8_t type, const void *payload, uint8_t len); // safe from any task
void link_send_status(uint8_t state, uint8_t count);

#endif
