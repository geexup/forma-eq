#include "Room.hpp"
#include <cstdio>
#include <cassert>
#include "Fixture.hpp"
int main() {
    Room r;
    fixture(r);
    assert(r.total == 45);
    double orig = 0, after = 0;
    for (int k = 0; k < bandsN; k++)
        if (r.good[k]) {
            double v = r.db[k], g = r.correction(fc(k));
            orig += v * v;
            after += (v + g) * (v + g);
            printf("%.1f %+.1f %+.1f %+.1f\n", fc(k), v, g, v + g);
        }
    assert(after < .45 * orig);
    printf("RMS %.2f => %.2f\n", sqrt(orig / r.total), sqrt(after / r.total));
    auto original = r;
    for (int density : {6, 18, 12}) {
        r.fit(density);
        int active = 0;
        for (auto band : r.filters)
            active += band.gain != 0;
        assert(active <= density && active > 0);
        printf("%d bands requested, %d active\n", density, active);
        for (int k = 0; k < 320; k++) {
            double f = 20 * pow(1000, k / 319.);
            double gain = r.correction(f);
            assert(std::isfinite(gain) && gain >= -18.01 && gain <= 2.01);
            if (density == 12)
                assert(gain == original.correction(f));
        }
    }
    assert(roomBands(0) == 12 && roomBands(999) == 12);
    Samples t = makeSweep(-22), y(toneSize);
    Room room;
    assert(measure(room, y, t) != 0);
    Bell b;
    b.design(rate, 87, 2, 11.);
    for (int j = 0; j < toneSize; j++)
        y[j] = .12 * b.process(j > 19293 ? t[j - 19293] : 0, 0) + .00003 * (drand48() - .5);
    int e = measure(room, y, t);
    printf("test code %d, delay %.5f, bands %d quality %.1f %.1f\n", e, room.delay, room.total,
           room.passes[0].quality, room.passes[1].quality);
    assert(!e && fabs(room.delay - 19293. / rate) < .001 && room.total >= 42);
    for (int k = 0; k < bandsN; k++)
        if (room.good[k])
            assert(fabs(room.db[k] - bellGain({87, 2, 11.}, fc(k))) < 1.);
    for (float &v : y)
        v = .02 * (drand48() - .5);
    assert(measure(room, y, t) != 0);
    y[5] = .96;
    assert(measure(room, y, t) == 2);
}
