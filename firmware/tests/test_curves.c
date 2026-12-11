// Host checks for esp32-revd/main/ptr_curves.c against values worked out from the OS sources.
#include <math.h>
#include <stdio.h>

#include "ptr_curves.h"

static int fails;
static void near(const char *what, double got, double want, double tol) {
    int ok = fabs(got - want) <= tol;
    if (!ok) fails++;
    printf("%s %-46s got %.4f want %.4f\n", ok ? "ok  " : "FAIL", what, got, want);
}

int main(void) {
    curve_cfg_t c;

    curve_default(&c, CURVE_LIBINPUT);  // speed 0, 1000 dpi: factor = profile(v), v in counts/ms
    near("libinput 0.04 counts/ms (decelerated)", curve_gain(&c, 0.04, 8), 10 * 0.04 + 0.3, 1e-3);
    near("libinput 0.2 counts/ms (1:1)", curve_gain(&c, 0.2, 8), 1.0, 1e-3);
    near("libinput 0.8 counts/ms (incline)", curve_gain(&c, 0.8, 8), 1.1 * 0.4 + 1, 2e-3);
    near("libinput 5 counts/ms (capped)", curve_gain(&c, 5, 8), 2.0, 1e-3);
    c.speed = 1.0f;  // threshold 0.2 (floor), incline 1.85, max 3.5
    near("libinput speed 1, 0.8 counts/ms", curve_gain(&c, 0.8, 8), 1.85 * 0.6 + 1, 2e-3);

    curve_default(&c, CURVE_MAC_TABLE);  // 0.6875, 400 dpi
    near("mac table 0.6875, 10 counts/report", curve_gain(&c, 1.25, 8), 0.618, 2e-3);
    c.speed = 0;
    near("mac table 0 = 96/dpi", curve_gain(&c, 1.25, 8), 96.0 / 400, 1e-6);
    c.speed = 1.0f;  // curve 1 alone: 40 counts -> x 6.7 on (4.30769,16.5)-(12,95)
    near("mac table 1.0, 40 counts/report", curve_gain(&c, 5, 8),
         (16.5 + (95 - 16.5) / (12 - 4.307693) * (6.7 - 4.307693)) * 96 / 67 / 40, 2e-3);
    c.speed = 3.0f;  // curve 1 scaled by (3 + 1) / 2
    near("mac table 3.0 = 2 x table 1.0", curve_gain(&c, 5, 8),
         2 * (16.5 + (95 - 16.5) / (12 - 4.307693) * (6.7 - 4.307693)) * 96 / 67 / 40, 2e-3);

    curve_default(&c, CURVE_MAC_PARAM);  // 0.6875: x = 10 * 67 / 400 = 1.675
    double x = 1.675, p = 0.94 * x + pow(0.71 * x, 2) + pow(0.12 * x, 3);
    near("mac parametric 0.6875, 10 counts/report", curve_gain(&c, 1.25, 8), p * 96 / 67 / 10, 1e-3);
    // continuity at the tangents (t1 8.4 -> 50.15 counts, t2 17 -> 101.5 counts)
    double a = curve_gain(&c, 50.0 / 8, 8) * 50, b = curve_gain(&c, 50.3 / 8, 8) * 50.3;
    near("mac parametric continuous at t1 (step < 1 pt)", fabs(b - a) < 1.0, 1, 0);
    a = curve_gain(&c, 101.4 / 8, 8) * 101.4; b = curve_gain(&c, 101.6 / 8, 8) * 101.6;
    near("mac parametric continuous at t2 (step < 1 pt)", fabs(b - a) < 1.0, 1, 0);

    curve_default(&c, CURVE_WINDOWS);
    near("windows 4.375 counts/ms", curve_gain(&c, 4.375, 8), 3.30972978 / 4.375, 1e-6);

    // whole pixels with the fraction carried: 100 reports of 1 count at 0.24 px -> 24 px
    curve_default(&c, CURVE_MAC_TABLE);
    c.speed = 0;
    curve_state_t st;
    curve_reset(&st);
    int total = 0;
    for (int i = 0; i < 100; i++) {
        int16_t dx = 1, dy = 0;
        curve_apply(&c, &st, 1000000 + i * 8000, &dx, &dy);
        total += dx;
    }
    near("remainders carry (100 x 0.24 px)", total + st.rx, 24, 1e-6);

    printf(fails ? "%d FAILED\n" : "all curve checks passed\n", fails);
    return fails != 0;
}
