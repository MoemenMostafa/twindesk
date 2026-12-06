#include "hid_parser.h"

#include <string.h>

#define PAGE_GENERIC_DESKTOP 0x01u
#define PAGE_KEYBOARD        0x07u
#define PAGE_BUTTON          0x09u
#define PAGE_CONSUMER        0x0Cu

#define APP_POINTER  ((PAGE_GENERIC_DESKTOP << 16) | 0x01u)
#define APP_MOUSE    ((PAGE_GENERIC_DESKTOP << 16) | 0x02u)
#define APP_KEYBOARD ((PAGE_GENERIC_DESKTOP << 16) | 0x06u)
#define APP_KEYPAD   ((PAGE_GENERIC_DESKTOP << 16) | 0x07u)
#define APP_CONSUMER ((PAGE_CONSUMER << 16) | 0x01u)

#define MAX_USAGES 16
#define MAX_DEPTH  8
#define MAX_PUSH   4

typedef struct {
    uint32_t page;
    int32_t logical_min, logical_max;
    uint32_t report_size, report_count;
    uint8_t report_id;
} globals_t;

static hidp_report_t *get_report(hidp_layout_t *lay, uint8_t id) {
    for (uint8_t i = 0; i < lay->count; i++)
        if (lay->reports[i].id == id) return &lay->reports[i];
    if (lay->count >= HIDP_MAX_REPORTS) return NULL;
    hidp_report_t *r = &lay->reports[lay->count++];
    memset(r, 0, sizeof(*r));
    r->id = id;
    return r;
}

static int32_t sext(uint32_t v, uint8_t size) {
    if (size == 0 || size >= 32) return (int32_t)v;
    uint32_t m = 1u << (size - 1);
    return (int32_t)((v ^ m) - m);
}

static uint32_t item_u(const uint8_t *p, uint8_t n) {
    uint32_t v = 0;
    for (uint8_t i = 0; i < n; i++) v |= (uint32_t)p[i] << (8 * i);
    return v;
}

static int32_t item_s(const uint8_t *p, uint8_t n) {
    return n ? sext(item_u(p, n), (uint8_t)(n * 8)) : 0;
}

static bool is_mouse_app(uint32_t app) { return app == APP_MOUSE || app == APP_POINTER; }
static bool is_kbd_app(uint32_t app) { return app == APP_KEYBOARD || app == APP_KEYPAD; }

bool hidp_parse(const uint8_t *desc, uint16_t len, hidp_layout_t *out) {
    memset(out, 0, sizeof(*out));
    globals_t g = {0}, stack[MAX_PUSH];
    uint8_t sp = 0;
    uint32_t usages[MAX_USAGES];
    uint8_t n_usages = 0;
    uint32_t umin = 0, umax = 0;
    bool have_range = false;
    uint32_t app_at[MAX_DEPTH] = {0};
    uint8_t depth = 0;
    uint32_t app = 0;

    uint16_t i = 0;
    while (i < len) {
        uint8_t b = desc[i++];
        if (b == 0xFE) { // long item: skip
            if (i + 1 >= len) break;
            i = (uint16_t)(i + 2 + desc[i]);
            continue;
        }
        uint8_t n = b & 3u;
        if (n == 3) n = 4;
        if ((uint32_t)i + n > len) break;
        const uint8_t *d = &desc[i];
        i = (uint16_t)(i + n);
        uint8_t type = (b >> 2) & 3u, tag = (b >> 4) & 0xFu;

        if (type == 1) { // global
            switch (tag) {
            case 0x0: g.page = item_u(d, n); break;
            case 0x1: g.logical_min = item_s(d, n); break;
            case 0x2: g.logical_max = item_s(d, n); break;
            case 0x7: g.report_size = item_u(d, n); break;
            case 0x8: g.report_id = (uint8_t)item_u(d, n); out->uses_ids = true; break;
            case 0x9: g.report_count = item_u(d, n); break;
            case 0xA: if (sp < MAX_PUSH) stack[sp++] = g; break;
            case 0xB: if (sp) g = stack[--sp]; break;
            default: break;
            }
        } else if (type == 2) { // local
            uint32_t u = item_u(d, n);
            if (n < 4) u |= g.page << 16;
            switch (tag) {
            case 0x0: if (n_usages < MAX_USAGES) usages[n_usages++] = u; break;
            case 0x1: umin = u; have_range = true; break;
            case 0x2: umax = u; have_range = true; break;
            default: break;
            }
        } else if (type == 0) { // main
            if (tag == 0xA) { // collection
                uint32_t first = n_usages ? usages[0] : (have_range ? umin : 0);
                if (depth < MAX_DEPTH) app_at[depth] = app;
                depth++;
                if (item_u(d, n) == 1) app = first; // application collection
            } else if (tag == 0xC) { // end collection
                if (depth) depth--;
                if (depth < MAX_DEPTH) app = app_at[depth];
            } else if (tag == 0x8) { // input
                uint32_t flags = item_u(d, n);
                hidp_report_t *r = get_report(out, g.report_id);
                if (!r) goto clear_locals;
                uint32_t size = g.report_size, count = g.report_count;
                uint16_t start = r->total_bits;
                bool constant = flags & 1u, variable = flags & 2u, relative = flags & 4u;
                bool sgn = g.logical_min < 0;

                if (!constant && size > 0 && size <= 32) {
                    if (variable) {
                        for (uint32_t k = 0; k < count; k++) {
                            uint32_t u;
                            if (n_usages) u = usages[k < n_usages ? k : (uint32_t)n_usages - 1];
                            else if (have_range) { u = umin + k; if (u > umax) u = umax; }
                            else continue;
                            uint16_t page = (uint16_t)(u >> 16), id = (uint16_t)(u & 0xFFFF);
                            uint16_t bit = (uint16_t)(start + k * size);

                            if (page == PAGE_KEYBOARD && is_kbd_app(app) && size == 1) {
                                if (id >= 0xE0 && id <= 0xE7) {
                                    if (!r->mods.present) { r->mods = (hidp_field_t){bit, 1, false, true}; r->mods_first = (uint8_t)id; }
                                    r->mods_count++;
                                } else {
                                    if (!r->key_bitmap.present) { r->key_bitmap = (hidp_field_t){bit, 1, false, true}; r->bitmap_first = id; }
                                    r->bitmap_count++;
                                }
                            } else if (page == PAGE_BUTTON && is_mouse_app(app) && size == 1) {
                                if (!r->buttons.present) r->buttons = (hidp_field_t){bit, 1, false, true};
                                if (r->button_count < 8) r->button_count++;
                            } else if (page == PAGE_GENERIC_DESKTOP && is_mouse_app(app) && relative) {
                                hidp_field_t f = {bit, (uint8_t)size, sgn, true};
                                if (id == 0x30 && !r->x.present) r->x = f;
                                else if (id == 0x31 && !r->y.present) r->y = f;
                                else if (id == 0x38 && !r->wheel.present) r->wheel = f;
                            } else if (page == PAGE_CONSUMER && id == 0x238 && is_mouse_app(app)) {
                                if (!r->pan.present) r->pan = (hidp_field_t){bit, (uint8_t)size, sgn, true};
                            } else if (page == PAGE_CONSUMER && app == APP_CONSUMER && size == 1) {
                                if (r->cons_bits < HIDP_MAX_CONSUMER_BITS) {
                                    r->cons_bit_usage[r->cons_bits] = id;
                                    r->cons_bit_offset[r->cons_bits] = bit;
                                    r->cons_bits++;
                                }
                            }
                        }
                    } else { // array
                        uint32_t first = have_range ? umin : (n_usages ? usages[0] : (g.page << 16));
                        uint16_t page = (uint16_t)(first >> 16);
                        if (page == PAGE_KEYBOARD && is_kbd_app(app) && !r->key_array.present) {
                            r->key_array = (hidp_field_t){start, (uint8_t)size, false, true};
                            r->key_count = (uint8_t)(count > 255 ? 255 : count);
                            r->key_min = (uint8_t)(first & 0xFF);
                            r->key_logical_min = g.logical_min;
                        } else if (page == PAGE_CONSUMER && app == APP_CONSUMER && !r->cons_array.present) {
                            r->cons_array = (hidp_field_t){start, (uint8_t)size, false, true};
                            r->cons_count = (uint8_t)(count > 255 ? 255 : count);
                            r->cons_min = (uint16_t)(first & 0xFFFF);
                            r->cons_logical_min = g.logical_min;
                        }
                    }
                }
                r->total_bits = (uint16_t)(r->total_bits + size * count);
            }
        clear_locals:
            if (tag == 0x8 || tag == 0x9 || tag == 0xB || tag == 0xA || tag == 0xC) {
                n_usages = 0;
                have_range = false;
                umin = umax = 0;
            }
        }
    }

    // drop reports with nothing useful
    uint8_t w = 0;
    for (uint8_t k = 0; k < out->count; k++) {
        hidp_report_t *r = &out->reports[k];
        bool useful = r->mods.present || r->key_array.present || r->key_bitmap.present || r->x.present ||
                      r->buttons.present || r->wheel.present || r->cons_array.present || r->cons_bits;
        if (useful) out->reports[w++] = *r;
    }
    out->count = w;
    return w > 0;
}

static uint32_t get_bits(const uint8_t *data, uint16_t len, uint16_t bit, uint8_t size) {
    uint32_t v = 0;
    for (uint8_t k = 0; k < size; k++) {
        uint32_t pos = (uint32_t)bit + k;
        if ((pos >> 3) >= len) return 0;
        if (data[pos >> 3] & (1u << (pos & 7))) v |= 1u << k;
    }
    return v;
}

static int32_t field_val(const hidp_field_t *f, const uint8_t *data, uint16_t len) {
    if (!f->present) return 0;
    uint32_t v = get_bits(data, len, f->bit, f->size);
    return f->is_signed ? sext(v, f->size) : (int32_t)v;
}

static int32_t clamp(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : (v > hi ? hi : v); }

static void add_key(hidp_result_t *res, uint8_t *n, uint8_t usage) {
    if (usage >= 0xE0 && usage <= 0xE7) { res->mods |= (uint8_t)(1u << (usage - 0xE0)); return; }
    for (uint8_t i = 0; i < *n; i++) if (res->keys[i] == usage) return;
    if (*n < 6) res->keys[(*n)++] = usage;
}

bool hidp_process(const hidp_layout_t *lay, uint8_t report_id, const uint8_t *data, uint16_t len,
                  hidp_result_t *res) {
    memset(res, 0, sizeof(*res));
    const hidp_report_t *r = NULL;
    for (uint8_t i = 0; i < lay->count; i++) {
        if (!lay->uses_ids || lay->reports[i].id == report_id) { r = &lay->reports[i]; break; }
    }
    if (!r) return false;

    if (r->mods.present || r->key_array.present || r->key_bitmap.present) {
        uint8_t nk = 0;
        res->has_kbd = true;
        for (uint8_t i = 0; i < r->mods_count; i++)
            if (get_bits(data, len, (uint16_t)(r->mods.bit + i), 1)) add_key(res, &nk, (uint8_t)(r->mods_first + i));
        for (uint8_t i = 0; i < r->key_count; i++) {
            int32_t v = (int32_t)get_bits(data, len, (uint16_t)(r->key_array.bit + i * r->key_array.size), r->key_array.size);
            int32_t usage = r->key_min + (v - r->key_logical_min);
            if (usage == 0x01) return false; // phantom state (too many keys): keep the previous state
            if (usage >= 0x04 && usage <= 0xFF) add_key(res, &nk, (uint8_t)usage);
        }
        for (uint16_t i = 0; i < r->bitmap_count; i++) {
            if (get_bits(data, len, (uint16_t)(r->key_bitmap.bit + i), 1)) {
                uint32_t usage = r->bitmap_first + i;
                if (usage >= 0x04 && usage <= 0xFF) add_key(res, &nk, (uint8_t)usage);
            }
        }
    }

    if (r->x.present || r->buttons.present || r->wheel.present) {
        res->has_mouse = true;
        for (uint8_t i = 0; i < r->button_count; i++)
            if (get_bits(data, len, (uint16_t)(r->buttons.bit + i), 1)) res->buttons |= (uint8_t)(1u << i);
        res->dx = (int16_t)clamp(field_val(&r->x, data, len), -32768, 32767);
        res->dy = (int16_t)clamp(field_val(&r->y, data, len), -32768, 32767);
        res->wheel = (int8_t)clamp(field_val(&r->wheel, data, len), -127, 127);
        res->pan = (int8_t)clamp(field_val(&r->pan, data, len), -127, 127);
    }

    if (r->cons_array.present || r->cons_bits) {
        res->has_consumer = true;
        for (uint8_t i = 0; i < r->cons_count && !res->consumer; i++) {
            int32_t v = (int32_t)get_bits(data, len, (uint16_t)(r->cons_array.bit + i * r->cons_array.size), r->cons_array.size);
            if (v != 0 && v >= r->cons_logical_min) res->consumer = (uint16_t)(r->cons_min + (v - r->cons_logical_min));
        }
        for (uint8_t i = 0; i < r->cons_bits && !res->consumer; i++)
            if (get_bits(data, len, r->cons_bit_offset[i], 1)) res->consumer = r->cons_bit_usage[i];
    }
    return res->has_kbd || res->has_mouse || res->has_consumer;
}

void hidp_boot_keyboard(hidp_layout_t *out) {
    memset(out, 0, sizeof(*out));
    hidp_report_t *r = &out->reports[0];
    out->count = 1;
    r->mods = (hidp_field_t){0, 1, false, true};
    r->mods_first = 0xE0;
    r->mods_count = 8;
    r->key_array = (hidp_field_t){16, 8, false, true};
    r->key_count = 6;
    r->total_bits = 64;
}

void hidp_boot_mouse(hidp_layout_t *out) {
    memset(out, 0, sizeof(*out));
    hidp_report_t *r = &out->reports[0];
    out->count = 1;
    r->buttons = (hidp_field_t){0, 1, false, true};
    r->button_count = 3;
    r->x = (hidp_field_t){8, 8, true, true};
    r->y = (hidp_field_t){16, 8, true, true};
    r->wheel = (hidp_field_t){24, 8, true, true};
    r->total_bits = 32;
}
