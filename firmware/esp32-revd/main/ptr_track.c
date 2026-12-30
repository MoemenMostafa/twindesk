// Pointer timeline: see ptr_track.h.
#include "ptr_track.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

void ptr_track_reset(ptr_track_t *k, bool absolute) {
    memset(k, 0, sizeof(*k));
    k->absolute = absolute;
    k->gap_est = 10000;
    k->delay = 20000;
}

static void push(ptr_track_t *k, int64_t t, int32_t x, int32_t y) {
    if (k->n == 8) {
        memmove(&k->p[0], &k->p[1], 7 * sizeof(k->p[0]));
        k->n = 7;
    }
    k->p[k->n++] = (pt_point_t){t, x, y};
}

static void bridge_end(ptr_track_t *k, int64_t now) {
    if (!k->bridging) return;
    k->bridging = false;
    k->rec_until = now + PT_RECOVER_US;
}

void ptr_track_in(ptr_track_t *k, int64_t now, int32_t x, int32_t y) {
    if (k->gap_est < 4000) k->gap_est = 10000;
    x += k->off_x;
    y += k->off_y;
    pt_point_t *last = k->n ? &k->p[k->n - 1] : NULL;
    if (last && x == last->x && y == last->y) return;  // no movement: nothing new on the timeline
    int64_t gap = now - k->raw_last;
    if (last && gap > 4000 && gap < 20000) k->gap_est += ((float)gap - k->gap_est) * 0.1f;
    if (!last || gap > PT_BRIDGE_US) {  // the hand was still: start again from where it stopped
        int32_t ox = last ? last->x : x, oy = last ? last->y : y;
        bool far = k->absolute && llabs((int64_t)x - ox) + llabs((int64_t)y - oy) > 2000;  // new PC, centre
        if (far) {
            k->rec_dx = k->rec_dy = 0;
            k->g_x = k->g_y = 0;
        }
        bridge_end(k, now);
        k->starving = k->burst = false;
        k->n = 0;
        push(k, now - (int64_t)k->gap_est, far ? x : ox, far ? y : oy);  // its first move spread over a gap
        push(k, now, x, y);
    } else {
        int64_t t;
        if (gap > (int64_t)(1.5f * k->gap_est) || (k->burst && gap < 4000)) {
            // Late, or right behind a late one: the mouse held these and sent them at once. It took
            // them one usual gap apart, so put them back there, as far back as the point the output
            // has reached: they then continue the path the bridge drew instead of jumping ahead.
            k->burst = true;
            t = last->t + (int64_t)k->gap_est;
            if (t < now - k->delay) t = now - k->delay;
        } else {  // on time, or a little bunched: spaced ~0.7 of the usual gap, not before now
            k->burst = false;
            t = last->t + (int64_t)(0.7f * k->gap_est);
            if (t < now) t = now;
        }
        if (t > now + 8000) t = now + 8000;
        push(k, t, x, y);
    }
    k->raw_last = now;
}

/* One axis of the recovery after a bridge. While the bridge's direction is set, a position behind
   the last one given out is held, so the held reports arriving at once never step the pointer back.
   It ends once the real path passes it. It lets go (returns how far the real path is behind) when
   the hand stopped in the gap (no report for PT_BRIDGE_US), when the real path turns the other way
   (the hand reversed), or PT_RECOVER_US after the bridge. */
static int32_t recover(int8_t *dir, int32_t *c, int32_t out, int32_t real_step, bool bridging, bool expired) {
    if (!*dir) return 0;
    bool behind = *dir > 0 ? *c < out : *c > out;
    if (!behind) {
        if (!bridging) *dir = 0;
        return 0;
    }
    bool reversed = *dir > 0 ? real_step < 0 : real_step > 0;
    int32_t d = out - *c;
    *c = out;
    if (bridging || !(expired || reversed)) return 0;
    *dir = 0;
    return d;
}

static int32_t fade(int32_t g, int64_t t0, int64_t now) {
    if (!g || now - t0 >= PT_GLIDE_US) return 0;
    return (int32_t)lround(g * (1.0 - (double)(now - t0) / PT_GLIDE_US));
}

bool ptr_track_out(ptr_track_t *k, int64_t now, int64_t delay_us, int32_t *x, int32_t *y) {
    if (!k->n) return false;
    k->delay = delay_us;
    int n = k->n;
    pt_point_t *p = k->p;
    const pt_point_t *nw = &p[n - 1];
    int64_t target = now - delay_us;
    double cx, cy;
    bool bridged_now = false;
    if (target <= p[0].t) {
        cx = p[0].x;
        cy = p[0].y;
        k->starving = false;
    } else if (target > nw->t) {
        cx = nw->x;
        cy = nw->y;
        // Moving: at least three real reports since the hand started (a single nudge isn't carried
        // on), still moving over the last two gaps, and the newest is recent (else the hand stopped).
        const pt_point_t *a = &p[n >= 3 ? n - 3 : 0];
        bool moving = n >= 4 && (nw->x != p[n - 2].x || nw->y != p[n - 2].y) && (nw->x != a->x || nw->y != a->y) &&
                      now - k->raw_last < PT_BRIDGE_US && nw->t > a->t;
        if (moving) {
            if (!k->starving) {
                k->starving = true;
                k->starved++;
            }
            // Bridge: carry on at the speed of the last two gaps, easing linearly to 0 over PT_BRIDGE_US.
            double e = (double)(target - nw->t);
            if (e > PT_BRIDGE_US) e = PT_BRIDGE_US;
            double s = (e - e * e / (2.0 * PT_BRIDGE_US)) / (double)(nw->t - a->t);
            cx += (double)(nw->x - a->x) * s;
            cy += (double)(nw->y - a->y) * s;
            bridged_now = true;
            if (!k->bridging) {
                k->bridging = true;
                k->bridged++;
                k->rec_dx = (int8_t)((nw->x > a->x) - (nw->x < a->x));
                k->rec_dy = (int8_t)((nw->y > a->y) - (nw->y < a->y));
            }
        }
    } else {
        k->starving = false;
        int i = 0;
        while (i < n - 2 && p[i + 1].t <= target) i++;
        int64_t dt = p[i + 1].t - p[i].t;
        double f = dt > 0 ? (double)(target - p[i].t) / (double)dt : 1.0;
        cx = p[i].x + (p[i + 1].x - p[i].x) * f;
        cy = p[i].y + (p[i + 1].y - p[i].y) * f;
    }
    bool stopped = !bridged_now && k->bridging && target > nw->t;  // bridge ran out with no new report
    if (!bridged_now) bridge_end(k, now);
    int32_t ix = (int32_t)floor(cx + 0.5), iy = (int32_t)floor(cy + 0.5);
    if (k->absolute) {
        ix = ix < 0 ? 0 : ix > PT_ABS_MAX ? PT_ABS_MAX : ix;
        iy = iy < 0 ? 0 : iy > PT_ABS_MAX ? PT_ABS_MAX : iy;
    }
    int32_t rx = ix, ry = iy;  // where the real path is, before taking back an overshoot
    ix += fade(k->g_x, k->g_t0, now);
    iy += fade(k->g_y, k->g_t0, now);
    if (k->out_valid) {
        bool expired = stopped || now > k->rec_until;
        int32_t sx = n >= 2 ? nw->x - p[n - 2].x : 0, sy = n >= 2 ? nw->y - p[n - 2].y : 0;
        int32_t lx = recover(&k->rec_dx, &ix, k->out_x, sx, k->bridging, expired);
        int32_t ly = recover(&k->rec_dy, &iy, k->out_y, sy, k->bridging, expired);
        if ((lx || ly) && k->absolute) {  // take the overshoot back gradually
            k->g_x = lx ? k->out_x - rx : fade(k->g_x, k->g_t0, now);
            k->g_y = ly ? k->out_y - ry : fade(k->g_y, k->g_t0, now);
            k->g_t0 = now;
        } else if (lx || ly) {  // relative: keep what was shown; the real path continues from there
            for (int i = 0; i < n; i++) {
                p[i].x += lx;
                p[i].y += ly;
            }
            k->off_x += lx;
            k->off_y += ly;
        }
    }
    *x = ix;
    *y = iy;
    bool changed = !k->out_valid || ix != k->out_x || iy != k->out_y;
    k->out_valid = true;
    k->out_x = ix;
    k->out_y = iy;
    return changed;
}

void ptr_track_settle(ptr_track_t *k, int64_t now) {
    if (!k->n) return;
    pt_point_t nw = k->p[k->n - 1];
    if (!k->absolute && k->out_valid) {  // relative: keep what a bridge already showed past the newest
        if (k->rec_dx && (k->rec_dx > 0 ? k->out_x > nw.x : k->out_x < nw.x)) {
            k->off_x += k->out_x - nw.x;
            nw.x = k->out_x;
        }
        if (k->rec_dy && (k->rec_dy > 0 ? k->out_y > nw.y : k->out_y < nw.y)) {
            k->off_y += k->out_y - nw.y;
            nw.y = k->out_y;
        }
    }
    nw.t = now;
    k->p[0] = nw;
    k->n = 1;
    k->rec_dx = k->rec_dy = 0;
    k->g_x = k->g_y = 0;
    k->bridging = k->starving = k->burst = false;
}

bool ptr_track_due(const ptr_track_t *k, int32_t x, int32_t y, int32_t sent_x, int32_t sent_y) {
    return x + k->off_x != sent_x || y + k->off_y != sent_y;
}

int16_t ptr_track_rel_step(int32_t target, int32_t *sent) {
    int32_t d = target - *sent;
    if (d > 32767) d = 32767;
    if (d < -32767) d = -32767;
    *sent += d;
    return (int16_t)d;
}

bool ptr_raw_take(int32_t *x, int32_t *y, int32_t *sent_x, int32_t *sent_y, int16_t *dx, int16_t *dy) {
    *dx = ptr_track_rel_step(*x, sent_x);
    *dy = ptr_track_rel_step(*y, sent_y);
    if (*x == *sent_x && *y == *sent_y) *x = *y = *sent_x = *sent_y = 0;
    return *dx || *dy;
}

int ptr_smooth_line(const char *line) {
    return !strcmp(line, "smooth on") ? 1 : !strcmp(line, "smooth off") ? 0 : -1;
}
