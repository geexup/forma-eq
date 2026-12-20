#include "Analyzer.hpp"
#include <cassert>
#include "Fixture.hpp"
#include <cstdio>
int main() {
    Room room;
    fixture(room);
    Dsp a, b;
    ClubSettings c;
    FilterInfo punch[] = {{85, 1.5, 4}, {126, 4, -3}, {56, 4, -3}, {177, 4, -2}};
    int exact = 0;
    for (auto d : {&a, &b}) {
        d->prepare(rate);
        d->selected = 1;
        d->trimGoal = pow(10., -1.2 / 20.);
        for (int j = 0; j < 4; j++)
            d->set(j, punch[j]);
        for (int j = 0; j < baseCount; j++) {
            auto info = room.filters[j];
            info.gain *= .60;
            d->set(j + limit, info);
        }
    }
    float x[1024], l[1024], r[1024];
    double diff = 0;
    for (int k = 0; k < 480; k++) {
        if (k == 80 || k == 200 || k == 330) {
            c.enabled = true;
            b.club.set(c);
        }
        if (k == 150 || k == 280) {
            c.enabled = false;
            b.club.set(c);
        }
        if (k == 320) {
            a.selected = 0;
            b.selected = 0;
        }
        if (k >= 350) {
            c.attacks = k % 2;
            c.hz = 50 + k % 36;
            c.db10 = k % 41;
            c.q10 = 30 + k % 31;
            b.club.set(c);
        }
        for (int j = 0; j < 512; j++) {
            int t = (j + k * 512) % 17640;
            x[2 * j] = .32 * exp(-t / 3000.) * sin(t * 2 * M_PI * 65 / rate) + .05 * (drand48() - .5);
            x[2 * j + 1] = -.4 * x[2 * j] + .11 * cos(t * 2 * M_PI * 550 / rate);
        }
        a.block(x, l, 512);
        b.block(x, r, 512);
        if (!c.enabled || !a.selected) {
            if ((k >= 150 && k < 153) || (k >= 280 && k < 283) || (k >= 320 && k < 325))
                continue;
            assert(!memcmp(l, r, sizeof r));
            exact += 512;
            if (!a.selected)
                assert(!memcmp(x, r, sizeof x));
        } else if (c.enabled)
            for (int s = 0; s < 1024; s++)
                diff += fabs(l[s] - r[s]);
    }
    assert(diff > 1.0 && b.clamps == 0);
    printf(
        "Synthetic room + Punch, Club toggle: %d bypass frames bit-identical, effect present, no clipping.\n",
        exact);
}
