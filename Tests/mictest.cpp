#include "Analyzer.hpp"
#include <cstdio>
#include <cassert>
int main() {
    Dsp d;
    Analyzer a;
    MicStream mic;
    d.prepare(rate);
    Samples v(200000);
    for (float &x : v)
        x = .19 * (drand48() - .5);
    for (int j = 0; j < 350; j++) {
        float x[1024], y[1024], z[512];
        for (int i = 0; i < 512; i++) {
            int p = i + j * 512;
            x[2 * i] = x[2 * i + 1] = v[p];
            z[i] = p < 18147 ? 0 : .01 * v[p - 18147];
        }
        mic.append(z, 512);
        d.block(x, y, 512);
        if (j % 3 == 0)
            a.compute(d.ring, &mic);
    }
    printf("Lag %d, trim %.2f dB, valid %d\n", a.sync.delay, a.offset, a.sync.match);
    assert(a.sync.match && abs(a.sync.delay - 18147) < 2 && fabs(a.offset - 40) < 1);
    a.resetMic();
    assert(!a.sync.match && !a.hasOffset);
}
