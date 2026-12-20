#include "Analyzer.hpp"
#include <cassert>
#include "Fixture.hpp"
#include <cstdio>
int main() {
    Room room;
    fixture(room);
    double worst = 0;
    Dsp d;
    for (int density : {6, defaultRoomBands, baseCount}) {
        room.fit(density);
        for (double amt : {0., .25, .5, 1.})
            for (bool punch : {false, true})
                for (double f :
                     {50., 62., 82., 103., 125., 162., 200., 300., 450., 800., 1100., 3000., 5000., 10000.}) {
                    d.prepare(rate);
                    d.selected = 1;
                    for (int j = 0; j < baseCount; j++) {
                        auto band = room.filters[j];
                        band.gain *= amt;
                        d.set(j + limit, band);
                    }
                    FilterInfo kick{104, 1.22, punch ? 3. : 0.}, low{60, 1.2, punch ? 1.2 : 0.};
                    d.set(0, kick);
                    d.set(1, low);
                    d.trimGoal = .55;
                    double a = 0, b = 0;
                    for (int block = 0; block < 90; block++) {
                        float in[1024], out[1024];
                        for (int j = 0; j < 512; j++) {
                            in[2 * j] = .10 * sin(2 * M_PI * f * (block * 512 + j) / rate);
                            in[2 * j + 1] = 0;
                        }
                        if (block == 75)
                            d.selected = 0;
                        d.block(in, out, 512);
                        for (int j = 0; j < 1024; j += 2) {
                            assert(out[j + 1] == 0 && std::isfinite(out[j]));
                            if (block > 82)
                                assert(out[j] == in[j]);
                            if (block > 40 && block < 75) {
                                a += in[j] * in[j];
                                b += out[j] * out[j];
                            }
                        }
                    }
                    double expected =
                        room.correction(f, amt) + bellGain(kick, f) + bellGain(low, f) + 20 * log10(.55);
                    worst = std::max(worst, fabs(10 * log10(b / a) - expected));
                }
    }
    printf("336 configurations, worst measured error %.4f dB; A bypass identical, L/R isolated\n", worst);
    assert(worst < .12);
}
