// Pointer curves that imitate the PCs' own acceleration. Sources:
//  libinput: src/filter-mouse.c, filter.c, filter-private.h (1.31.3): linear profile, 2 velocity
//    trackers, Simpson's-rule average of the factor, deltas normalized to 1000 dpi.
//  macOS: Apple's IOHIDFamily, IOHIDEventSystemPlugIns/ IOHIDPointerScrollFilter.cpp,
//    IOHIDAcceleration.cpp, IOHIDAccelerationTable.cpp, IOHIDAccelerationAlgorithm.cpp: speed is
//    counts per report (no time), 400 dpi unless the device says, 67 Hz frame and 96/67 cursor
//    scale; the default table (defaultAccelTable) or the parametric HIDAccelCurves.
//  Windows: RawAccel's documented emulation of "Enhance pointer precision" (doc/Guide.md):
//    output speed vs input speed in counts/ms, linear between points. Approximate.

#include "ptr_curves.h"

#include <math.h>
#include <string.h>

const char *curve_name(uint8_t kind) {
    switch (kind) {
    case CURVE_LIBINPUT: return "Linux (libinput)";
    case CURVE_MAC_TABLE: return "macOS (table)";
    case CURVE_MAC_PARAM: return "macOS (parametric)";
    case CURVE_WINDOWS: return "Windows (EPP)";
    case CURVE_SIMPLE: return "simple";
    default: return "?";
    }
}

void curve_default(curve_cfg_t *c, uint8_t kind) {
    memset(c, 0, sizeof(*c));
    c->kind = kind;
    switch (kind) {
    case CURVE_LIBINPUT: c->speed = 0.0f; c->dpi = 1000.0f; break;
    case CURVE_MAC_TABLE:
    case CURVE_MAC_PARAM: c->speed = 0.6875f; c->dpi = 400.0f; break;
    case CURVE_WINDOWS: c->speed = 1.0f; c->dpi = 400.0f; break;
    default: c->kind = CURVE_SIMPLE; c->speed = 0.8f; c->accel = 2.0f; c->dpi = 1000.0f; break;
    }
}

void curve_reset(curve_state_t *st) {
    memset(st, 0, sizeof(*st));
    st->built_speed = -1.0f;
}

/* ------------------------------------------------------------ libinput */
// pointer_accel_profile_linear, with accelerator_set_speed's mapping of the speed setting
static double li_profile(double v_us, double s) {
    double thr = 0.4 - 0.25 * s;  // units/ms
    if (thr < 0.2) thr = 0.2;
    double max_accel = 2.0 + 1.5 * s, incline = 1.1 + 0.75 * s;
    double v = v_us * 1000.0, f;
    if (v < 0.07) f = 10.0 * v + 0.3;
    else if (v < thr) f = 1.0;
    else f = incline * (v - thr) + 1.0;
    return f < max_accel ? f : max_accel;
}

static double li_factor(const curve_cfg_t *c, curve_state_t *st, int64_t t, double nx, double ny) {
    // two trackers: the velocity of this report against the previous one; after 1 s, as if 1 s passed
    int64_t dt = t - st->t_prev_us;
    double d = hypot(nx, ny);
    double v = (st->t_prev_us == 0 || dt < 0 || dt > 1000000) ? d / 1000001.0 : d / (double)(dt + 1);
    double s = c->speed;
    double f = (li_profile(v, s) + li_profile(st->v_last, s) + 4.0 * li_profile((v + st->v_last) / 2.0, s)) / 6.0;
    st->v_last = v;
    return f;
}

/* ------------------------------------------------------------ macOS */
#define MAC_FRAME 67.0
#define MAC_CURSOR (96.0 / 67.0)

typedef struct { double x, y; } pt_t;

// defaultAccelTable, 16.16: curve 0 (acceleration 0.0) is the point (1, 1); curve 1 (1.0):
static const int32_t MAC_TBL1[9][2] = {
    {0x0000713B, 0x00006000}, {0x00044EC5, 0x00108000}, {0x000C0000, 0x005F0000},
    {0x0016EC4F, 0x008B0000}, {0x001D3B14, 0x00948000}, {0x00227627, 0x00960000},
    {0x00246276, 0x00960000}, {0x00260000, 0x00960000}, {0x00280000, 0x00960000},
};

// y on the line through (0,0) and the points; past the last point the last segment goes on
static double line_y(const pt_t *p, int n, double x) {
    double x0 = 0, y0 = 0;
    for (int i = 0; i < n; i++) {
        if (x <= p[i].x || i == n - 1) return y0 + (p[i].y - y0) / (p[i].x - x0) * (x - x0);
        x0 = p[i].x;
        y0 = p[i].y;
    }
    return 0;
}

static int add_point(pt_t *set, int n, double x, double y) {  // sorted by x, first one wins
    int i = 0;
    while (i < n && set[i].x < x) i++;
    if (i < n && set[i].x == x) return n;
    memmove(&set[i + 1], &set[i], (size_t)(n - i) * sizeof(pt_t));
    set[i] = (pt_t){x, y};
    return n + 1;
}

// CreateWithTable for tracking speed a: blend the two curves, then segments in counts/report -> points
static void mac_table_build(const curve_cfg_t *c, curve_state_t *st) {
    pt_t lo[1] = {{1.0, 1.0}}, hi[9], pts[12];
    for (int i = 0; i < 9; i++) hi[i] = (pt_t){MAC_TBL1[i][0] / 65536.0, MAC_TBL1[i][1] / 65536.0};
    double a = c->speed < 0 ? 0 : c->speed;
    int n = 0;
    if (a <= 0.0) {
        pts[n++] = lo[0];
    } else if (a < 1.0) {
        // Apple's blend: from the lower of the two curves toward the other by the ratio
        double r = a;
        for (int i = 0; i < 1; i++) {
            double o = line_y(hi, 9, lo[i].x);
            n = add_point(pts, n, lo[i].x, fmin(lo[i].y, o) + fabs(lo[i].y - o) * r);
        }
        for (int i = 0; i < 9; i++) {
            double o = line_y(lo, 1, hi[i].x);
            n = add_point(pts, n, hi[i].x, fmin(hi[i].y, o) + fabs(hi[i].y - o) * r);
        }
    } else {
        double k = (a + 1.0) / 2.0;  // past the last curve: its y scaled by (a + 1) / (1 + 1)
        for (int i = 0; i < 9; i++) pts[n++] = (pt_t){hi[i].x, hi[i].y * k};
    }
    double x0 = 0, y0 = 0, xs = c->dpi / MAC_FRAME;
    for (int i = 0; i < n; i++) {
        double x = pts[i].x * xs, y = pts[i].y * MAC_CURSOR, m = (y - y0) / (x - x0);
        st->seg_x[i] = x;
        st->seg_m[i] = m;
        st->seg_b[i] = y - m * x;
        x0 = x;
        y0 = y;
    }
    st->nseg = (uint8_t)n;
    st->built_speed = c->speed;
    st->built_dpi = c->dpi;
}

static double mac_table_out(const curve_cfg_t *c, curve_state_t *st, double v) {
    if (st->built_speed != c->speed || st->built_dpi != c->dpi) mac_table_build(c, st);
    int i = 0;
    while (i < st->nseg - 1 && v > st->seg_x[i]) i++;
    return st->seg_m[i] * v + st->seg_b[i];
}

// HIDAccelCurves: index, gain linear, parabolic, cubic, tangent linear, tangent parabolic root
static const float MAC_PARAMS[10][6] = {
    {0.0f, 1.00f, 0.00f, 0.00f, 8.0f, 0.0f},     {0.125f, 0.92f, 0.40f, 0.08f, 8.2f, 19.0f},
    {0.5f, 0.93f, 0.55f, 0.10f, 8.3f, 18.0f},    {0.6875f, 0.94f, 0.71f, 0.12f, 8.4f, 17.0f},
    {0.875f, 0.95f, 0.88f, 0.15f, 8.5f, 16.0f},  {1.0f, 0.96f, 1.06f, 0.18f, 8.6f, 15.0f},
    {1.5f, 0.97f, 1.25f, 0.22f, 8.7f, 14.0f},    {2.0f, 0.98f, 1.45f, 0.27f, 8.8f, 13.0f},
    {2.5f, 0.99f, 1.66f, 0.33f, 8.9f, 12.0f},    {3.0f, 1.00f, 1.88f, 0.40f, 9.0f, 12.0f},
};

static double mac_param_out(const curve_cfg_t *c, double v) {
    int cur = 0;
    for (int i = 0; i < 10; i++)
        if (MAC_PARAMS[i][0] <= c->speed) cur = i;
    double p[6];
    for (int k = 0; k < 6; k++) p[k] = MAC_PARAMS[cur][k];
    if (MAC_PARAMS[cur][0] < c->speed && cur < 9) {
        double r = (c->speed - MAC_PARAMS[cur][0]) / (MAC_PARAMS[cur + 1][0] - MAC_PARAMS[cur][0]);
        for (int k = 0; k < 6; k++) p[k] += (MAC_PARAMS[cur + 1][k] - MAC_PARAMS[cur][k]) * r;
    }
    double g1 = p[1], g2 = p[2], g3 = p[3], t1 = p[4], t2 = p[5];
    double x = v * MAC_FRAME / c->dpi, y;
#define POLY(q) (g1 * (q) + pow(g2 * (q), 2) + pow(g3 * (q), 3))
    if (x <= t1) {
        y = POLY(x);
    } else {
        double m0 = g1 + 2.0 * t1 * g2 * g2 + 3.0 * t1 * t1 * g3 * g3 * g3;
        double b0 = POLY(t1) - m0 * t1;
        if (t2 <= 0 || x <= t2) {
            y = m0 * x + b0;
        } else {
            double y1 = m0 * t2 + b0, m1 = 2.0 * y1 * m0, b1 = y1 * y1 - m1 * t2;
            y = sqrt(m1 * x + b1);
        }
    }
#undef POLY
    return y * MAC_CURSOR;
}

/* ------------------------------------------------------------ Windows */
// counts/ms in -> pixels/ms out, linear, through (0, 0) (RawAccel's EPP emulation, slider 10/20)
static const pt_t WIN_EPP[4] = {{1.505035, 0.85549892}, {4.375, 3.30972978}, {13.51, 15.17478447}, {140.0, 354.7026875}};

/* ------------------------------------------------------------ all */
void curve_scale(const curve_cfg_t *c, curve_state_t *st, int64_t t, double dx, double dy, double *ox, double *oy) {
    double g = 1.0;
    int64_t dt_us = st->t_prev_us ? t - st->t_prev_us : 0;
    switch (c->kind) {
    case CURVE_LIBINPUT: {
        double k = 1000.0 / c->dpi;  // normalize_for_dpi
        g = k * li_factor(c, st, t, dx * k, dy * k);
        break;
    }
    case CURVE_MAC_TABLE:
    case CURVE_MAC_PARAM: {
        double v = floor(hypot(dx, dy));
        if (v < 1.0) v = 1.0;
        g = (c->kind == CURVE_MAC_TABLE ? mac_table_out(c, st, v) : mac_param_out(c, v)) / v;
        break;
    }
    case CURVE_WINDOWS: {
        double ms = (dt_us <= 0 || dt_us > 100000) ? 8.0 : dt_us / 1000.0;  // a pause: assume 125 Hz
        if (ms < 1.0) ms = 1.0;
        double v = hypot(dx, dy) / ms;
        g = (v > 0 ? line_y(WIN_EPP, 4, v) / v : WIN_EPP[0].y / WIN_EPP[0].x) * c->speed;
        break;
    }
    default: {
        double ms = (dt_us <= 0 || dt_us > 60000) ? 8.0 : dt_us / 1000.0;
        if (dt_us <= 0 || dt_us > 60000) st->v_smooth = 0;
        if (ms < 1.0) ms = 1.0;
        double v = hypot(dx, dy) / ms;
        st->v_smooth += (v - st->v_smooth) * (ms / (ms + 20.0));
        double u = (st->v_smooth - 0.3) / (3.0 - 0.3);
        u = u < 0 ? 0 : u > 1 ? 1 : u;
        g = c->speed * (1.0 + c->accel * u * u * (3.0 - 2.0 * u));
        break;
    }
    }
    st->t_prev_us = t;
    *ox = dx * g;
    *oy = dy * g;
}

void curve_apply(const curve_cfg_t *c, curve_state_t *st, int64_t t, int16_t *dx, int16_t *dy) {
    if (!*dx && !*dy) return;
    double ox, oy;
    curve_scale(c, st, t, *dx, *dy, &ox, &oy);
    st->rx += ox;
    st->ry += oy;
    double wx = trunc(st->rx), wy = trunc(st->ry);
    if (wx > 32767) wx = 32767;
    if (wx < -32767) wx = -32767;
    if (wy > 32767) wy = 32767;
    if (wy < -32767) wy = -32767;
    st->rx -= wx;
    st->ry -= wy;
    *dx = (int16_t)wx;
    *dy = (int16_t)wy;
}

double curve_gain(const curve_cfg_t *c, double cpms, double period_ms) {
    curve_state_t st;
    curve_reset(&st);
    double d = cpms * period_ms, ox = 0, oy = 0, sum = 0;
    int64_t t = 1000000;
    for (int i = 0; i < 20; i++) {
        t += (int64_t)(period_ms * 1000.0);
        curve_scale(c, &st, t, d, 0, &ox, &oy);
        if (i >= 10) sum += ox;
    }
    return sum / (10.0 * d);
}
