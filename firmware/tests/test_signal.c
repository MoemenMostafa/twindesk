// Host checks for common/signal_stat.c: a minute of signal readings and mouse report gaps in, one
// summary out, and the packet a helper gets (../../helper/signal-cases.txt).
#include <stdio.h>
#include <string.h>

#include "signal_stat.h"

static int fails;
static void is(const char *what, long got, long want) {
    if (got != want) fails++;
    printf("%s %-62s got %ld want %ld\n", got == want ? "ok  " : "FAIL", what, got, want);
}
// The packets in helper/signal-cases.txt the switch can send: reading -> the file's hex.
static int packets(const char *path) {
    FILE *f = fopen(path, "r");
    char l[256];
    int n = 0;
    while (f && fgets(l, sizeof(l), f)) {
        char name[64], hex[32], rd[32], got[2 * SIG_PACKET + 1];
        if (sscanf(l, "packet | %63[^|]| %31[0-9a-f] | %31[^\n]", name, hex, rd) != 3) continue;
        if (!strcmp(rd, "none") || strlen(hex) != 2 * SIG_PACKET) continue;  // only for the helpers
        sig_sum_t s = {SIG_NONE, SIG_NO_SHARE, SIG_NONE, 0};
        int v, pm;
        const char *m = strchr(rd, 'm'), *k = strchr(rd, 'k');
        if (m && sscanf(m, "m%d", &v) == 1) s.mouse_db = (int8_t)v;
        if (m && sscanf(m, "m%*d,%d", &pm) == 1) s.late_pm = (uint16_t)pm;
        if (k && sscanf(k, "k%d", &v) == 1) s.kbd_db = (int8_t)v;
        uint8_t p[SIG_PACKET];
        sig_packet(p, 0, &s);
        for (int i = 0; i < SIG_PACKET; i++) sprintf(&got[2 * i], "%02x", p[i]);
        int ok = !strcmp(got, hex);
        if (!ok) fails++;
        printf("%s packet: %-54s got %s want %s\n", ok ? "ok  " : "FAIL", name, got, hex);
        n++;
    }
    if (f) fclose(f);
    return n;
}
static void samples(sig_stat_t *s, bool kbd, uint8_t slot, const int *db, int n) {
    for (int i = 0; i < n; i++) sig_sample(s, kbd, slot, db[i]);
}

int main(void) {
    sig_stat_t s;
    sig_reset(&s);
    sig_sum_t m = sig_minute(&s, 0);
    is("nothing measured: no mouse", m.mouse_db, SIG_NONE);
    is("nothing measured: no keyboard", m.kbd_db, SIG_NONE);
    is("nothing measured: no share", m.late_pm, SIG_NO_SHARE);

    samples(&s, false, 1, (const int[]){-14, -6, -9, -9, -13, -11}, 6);
    samples(&s, true, 2, (const int[]){-5, -6, -5}, 3);
    for (int i = 0; i < 100; i++) sig_gap(&s, i < 5 ? 24 : 23);
    m = sig_minute(&s, 1);
    is("median of six: between the middle two", m.mouse_db, -10);
    is("median of three", m.kbd_db, -5);
    is("5 of 100 reports 24 ms late", m.late_pm, 50);
    is("active PC kept", m.active, 1);
    m = sig_minute(&s, 0);
    is("the next minute starts empty: mouse", m.mouse_db, SIG_NONE);
    is("the next minute starts empty: keyboard", m.kbd_db, SIG_NONE);
    is("the next minute starts empty: share", m.late_pm, SIG_NO_SHARE);

    sig_sample(&s, false, 1, -9);
    for (int i = 0; i < 99; i++) sig_gap(&s, 40);
    m = sig_minute(&s, 0);
    is("99 reports are too few for a share", m.late_pm, SIG_NO_SHARE);
    is("but the signal is known", m.mouse_db, -9);

    sig_sample(&s, false, 1, -14);
    for (int i = 0; i < 200; i++) sig_gap(&s, 40);
    sig_sample(&s, false, 3, -2);
    m = sig_minute(&s, 0);
    is("another mouse: only its own samples", m.mouse_db, -2);
    is("another mouse: only its own reports", m.late_pm, SIG_NO_SHARE);

    sig_sample(&s, false, 3, -14);
    sig_sample(&s, true, 4, -3);
    sig_gone(&s, 3);
    m = sig_minute(&s, 0);
    is("a mouse that left takes its samples along", m.mouse_db, SIG_NONE);
    is("the keyboard stays", m.kbd_db, -3);

    samples(&s, false, 1, (const int[]){6, 6, 6}, 3);
    m = sig_minute(&s, 0);
    is("stronger than ideal counts as ideal", m.mouse_db, 0);
    for (int i = 0; i < 50; i++) sig_sample(&s, false, 1, i < 25 ? -20 : -4);
    is("more samples than room: the newest count", sig_minute(&s, 0).mouse_db, -4);
    is("BLE -72 dBm", sig_from_ble(-72), -12);
    is("BLE -40 dBm", sig_from_ble(-40), 0);

    is("packets read from the shared cases", packets("../../helper/signal-cases.txt"), 6);
    uint8_t q[SIG_PACKET];
    sig_packet(q, 1, &(sig_sum_t){-9, 52, -5, 0});
    is("the PC not in use gets no share", q[2] == 0xFF && q[3] == 0xFF && q[1] == 0xF7, 1);
    sig_packet(q, 0, &(sig_sum_t){SIG_NONE, 52, -5, 0});
    is("no share without a signal", q[2] == 0xFF && q[3] == 0xFF, 1);

    // the frame between the two chips
    uint8_t w[SIG_PACKED];
    sig_sum_t in = {-128, 1000, SIG_NONE, 1}, out = {0};
    sig_pack(w, &in);
    is("a whole frame is read", sig_unpack(&out, w, sizeof(w)), 1);
    is("frame: mouse", out.mouse_db, -128);
    is("frame: share", out.late_pm, 1000);
    is("frame: keyboard unknown", out.kbd_db, SIG_NONE);
    is("frame: active PC", out.active, 1);
    is("a short frame is refused", sig_unpack(&out, w, sizeof(w) - 1), 0);

    printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails ? 1 : 0;
}
