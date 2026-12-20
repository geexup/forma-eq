#include "Analyzer.hpp"
#include <cstdio>
#include <cassert>
int main() {
    Dsp dsp;
    for (double f : {30., 50., 63., 70., 78.7, 82., 88., 99., 125., 157.5, 162., 198., 222., 315., 445., 500.,
                     1000., 5000., 8000.}) {
        dsp.prepare(44100);
        double a = 0, b = 0;
        for (int k = 0; k < 44100; k++) {
            if (k == 4400)
                dsp.selected = 1;
            float in[] = {(float)(.25 * sin(2 * M_PI * f * k / 44100.)), 0};
            float out[2];
            dsp.block(in, out, 1);
            assert(out[1] == 0.);
            if (k < 4400)
                assert(out[0] == in[0]);
            if (k >= 22050) {
                a += in[0] * in[0];
                b += out[0] * out[0];
            }
        }
        double diff = 10 * log10(b / a);
        printf("%.1f Hz %.3f dB\n", f, diff);
        assert(diff <= .01 && diff >= -6.5);
        if (f == 82.)
            assert(diff < -5.8);
        if (f == 162.)
            assert(diff < -3.9);
    }
}
