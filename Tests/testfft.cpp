#include "Analyzer.hpp"
#include <cassert>
#include <cstdio>
int main() {
    Dsp d;
    Analyzer a;
    for (double f : {82., 162., 1000., 8000., 17500.}) {
        d.prepare(44100);
        d.selected = 1;
        a.reset();
        for (int j = 0; j < 90; j++) {
            float in[1024], out[1024];
            for (int i = 0; i < 512; i++) {
                double t = (i + 512 * j) / 44100.;
                in[2 * i] = .25 * sin(2 * M_PI * t * f);
                in[2 * i + 1] = -in[2 * i];
            }
            d.block(in, out, 512);
            if (j % 3 == 0)
                a.compute(d.ring);
        }
        int bin = std::max_element(a.curve[0], a.curve[0] + Analyzer::bins + 1) - a.curve[0];
        double actual = hertz(double(bin) / Analyzer::bins);
        double delta = a.curve[1][bin] - a.curve[0][bin];
        printf("%.1f Hz -> %.1f (%.1f dBFS), change %.3f dB\n", f, actual, a.curve[0][bin], delta);
        assert(fabs(actual - f) < std::max(5., f * .02));
        assert(fabs(delta - bellGain(eqSettings[0], f) - bellGain(eqSettings[1], f)) < .2);
        assert(fabs(a.curve[0][bin] + 12.04) < 2.5);
    }
}
