#include "Room.hpp"
#include <cassert>
#include <cstdio>
int main() {
    auto tone = makeSweep(-28);
    for (int ms : {120, 280, 450, 720}) {
        Room room;
        Samples y(toneSize);
        int lag = ms * rate / 1000;
        Bell low, mid;
        low.design(rate, 84, 1.2, 13);
        mid.design(rate, 610, 2.1, 4.0);
        for (int n = 0; n < toneSize; n++) {
            double s = 0;
            for (int e : {0, 313, 527, 860, 1390, 3800})
                if (n > lag + e)
                    s += (e == 0 ? 1. : .32 * exp(-e / 1500.)) * tone[n - lag - e];
            y[n] = .022 * low.process(mid.process(s, 0), 0) + .0001 * (drand48() - .5);
        }
        int result = measure(room, y, tone);
        printf("delay %d ms recovered %.0f ms: code %d, stable bands %d, peak %.1f dB\n", ms,
               room.delay * 1e3, result, room.total, room.db[5]);
        assert(result == 0 && fabs(room.delay - ms * .001) < .002 && room.total >= 35);
    }
}
