#include "idle_power.h"

void idle_open(idle_dev_t *d, uint32_t now) { *d = (idle_dev_t){.open = true, .last = now}; }

void idle_close(idle_dev_t *d) { *d = (idle_dev_t){0}; }

bool idle_input(idle_dev_t *d, bool held, uint32_t now) {
    if (!d->open) return false;
    bool was = d->saving;
    d->held = held;
    d->last = now;
    d->saving = false;
    return was;
}

bool idle_tick(idle_dev_t *d, uint32_t now, uint32_t idle_ms) {
    if (!d->open) return false;
    bool save = idle_ms && !d->held && now - d->last >= idle_ms;
    if (save == d->saving) return false;
    d->saving = save;
    d->asked = false;
    return true;
}

idle_do_t idle_step(idle_dev_t *d, idle_mode_t mode) {
    if (!d->open || mode == IP_CHANGING) return IP_NOTHING;
    if (!d->saving) return mode == IP_SNIFF ? IP_END_SNIFF : IP_NOTHING;
    if (mode == IP_SNIFF || d->asked) return IP_NOTHING;
    d->asked = true;
    return IP_ASK_SNIFF;
}
