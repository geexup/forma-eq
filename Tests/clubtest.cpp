#include "Analyzer.hpp"
#include <cassert>
#include <cstdio>
static void flat(Dsp &d, ClubSettings c) {
    d.prepare(rate);
    for (int j = 0; j < limit; j++)
        d.set(j, {65, 1, 0});
    d.selected = 1;
    d.club.set(c);
    float z[1024] = {};
    for (int i = 0; i < 60; i++)
        d.block(z, z, 512);
}
static double tone(Dsp &d, double f, double amp, int from, int to, int dur, bool exact = false) {
    double a = 0, b = 0;
    for (int k = 0; k < dur;) {
        int n = std::min(dur - k, 512);
        float x[1024], y[1024];
        for (int j = 0; j < n; j++) {
            x[2 * j] = amp * sin(2 * M_PI * f * (k + j) / rate);
            x[2 * j + 1] = -x[2 * j];
        }
        d.block(x, y, n);
        for (int j = 0; j < n; j++) {
            assert(fabs(y[2 * j]) <= 1 && y[2 * j] == -y[2 * j + 1]);
            if (k + j >= from && k + j < to) {
                if (exact && fabs(y[2 * j] - x[2 * j]) > 1.e-10) {
                    fprintf(stderr, "sample %d gate %.10f amount %.10f on %.10f mix %.10f delta %.12e\n",
                            k + j, d.club.gate, d.club.amount, d.club.on, d.mix, y[2 * j] - x[2 * j]);
                    assert(false);
                }
                a += x[2 * j] * x[2 * j];
                b += y[2 * j] * y[2 * j];
            }
        }
        k += n;
    }
    return 10 * log10(b / a);
}
int main() {
    Dsp d;
    ClubSettings c;
    c.enabled = true;
    assert(ClubSettings::unpack(c.pack()).pack() == c.pack());
    flat(d, c);
    double onset = tone(d, 65, .2, 882, 2646, 4410);
    double tail = tone(d, 65, .2, 13230, 20000, 21000, true);
    printf("Default onset 20-60ms %+.3f dB; steady %+.4f dB\n", onset, tail);
    assert(onset > 1.0 && onset < 2.6);
    c.attacks = false;
    double worst = 0;
    for (auto cfg : {ClubSettings{50, 30, 40, true, false}, c, ClubSettings{85, 60, 35, true, false}}) {
        for (double f : {30., 50., 56., 63., 65., 70., 85., 100., 125., 177., 400., 1500., 8000.}) {
            flat(d, cfg);
            double actual = tone(d, f, .2, rate / 2, rate, rate);
            double expected = cfg.gainAt(f);
            worst = std::max(worst, fabs(actual - expected));
        }
    }
    printf("Static bell, 39 checks, worst error %.5f dB\n", worst);
    assert(worst < .025);
    flat(d, c);
    tone(d, 65, .98, 0, rate, rate);
    assert(d.clamps == 0);
    c.enabled = false;
    d.club.set(c);
    tone(d, 65, .22, 2205, 8000, 8000, true);
    c.enabled = true;
    d.club.set(c);
    d.selected = 0;
    tone(d, 65, .25, 2205, 8000, 8000, true);
    c.db10 = 0;
    flat(d, c);
    tone(d, 65, .22, 5000, 8000, 8000, true);
    c.db10 = 30;
    c.attacks = true;
    flat(d, c);
    double a = 0, b = 0, tailMax = 0;
    for (int k = 0; k < 8; k++) {
        for (int n = 0; n < 22050; n++) {
            float in[2] = {(float)(.25 * exp(-n / 2400.) * sin(n * 2 * M_PI * 65 / rate)), 0}, out[2];
            d.block(in, out, 1);
            assert(out[1] == 0 && std::isfinite(out[0]));
            if (n < 3300 && k > 0) {
                a += in[0] * in[0];
                b += out[0] * out[0];
            }
            if (n > 11025)
                tailMax = std::max(tailMax, fabs(double(out[0] - in[0])));
        }
    }
    printf("Repeating kicks %+.3f dB, max change after 250 ms %.7f\n", 10 * log10(b / a), tailMax);
    assert(b > a * 1.1 && tailMax < .00001);
}
