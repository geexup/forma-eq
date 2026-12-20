#include "AudioIO.hpp"
#include "Analyzer.hpp"
#include <cassert>
#include <cstdio>

struct Buffers {
    UInt32 count;
    AudioBuffer buf[2];
    AudioBufferList *list() { return reinterpret_cast<AudioBufferList *>(this); }
};

static void routing(double fs) {
    Dsp d;
    d.prepare(fs);
    constexpr unsigned n = 1111;
    float l[n], r[n], x[2 * n], y[2 * n]{}, a[n]{}, b[n]{};
    for (unsigned i = 0; i < n; ++i) {
        l[i] = x[2 * i] = .3f * sin(i * .225);
        r[i] = x[2 * i + 1] = -.2f * cos(i * .1);
    }
    Buffers input = {2, {{1, sizeof l, l}, {1, sizeof r, r}}};
    Buffers packed = {1, {{2, sizeof y, y}}};
    Buffers output = {2, {{1, sizeof a, a}, {1, sizeof b, b}}};
    processBuffers(d, input.list(), packed.list());
    assert(!d.error && !memcmp(x, y, sizeof y));
    processBuffers(d, packed.list(), output.list());
    assert(!memcmp(l, a, sizeof l) && !memcmp(r, b, sizeof r));
    input.buf[1].mDataByteSize -= sizeof(float);
    processBuffers(d, input.list(), packed.list());
    assert(d.error);
    for (auto sample : y)
        assert(sample == 0);
    AudioStreamBasicDescription fmt = {
        fs, kAudioFormatLinearPCM, kAudioFormatFlagsNativeFloatPacked, 8, 1, 8, 2, 32, 0};
    assert(stereo(fmt));
    fmt.mChannelsPerFrame = 1;
    assert(!stereo(fmt));
    fmt.mChannelsPerFrame = 2;
    fmt.mSampleRate = 32000;
    assert(!stereo(fmt));
}

static void filter(double fs) {
    Dsp d;
    d.prepare(fs);
    Analyzer analyzer;
    FilterInfo band{13000, 2.1, -7};
    d.set(0, band);
    d.set(1, {162, 1.65, 0});
    d.selected = 1;
    double f = 15433, xx = 0, yy = 0;
    for (int k = 0; k < 200; k++) {
        float x[1024], y[1024];
        for (int j = 0; j < 512; j++)
            x[j * 2] = x[j * 2 + 1] = .1 * sin(2 * M_PI * f * (k * 512 + j) / fs);
        d.block(x, y, 512);
        if (k > 100)
            for (int j = 0; j < 1024; j++) {
                xx += x[j] * x[j];
                yy += y[j] * y[j];
            }
        if (k % 3 == 0)
            analyzer.compute(d.ring);
    }
    auto &c = analyzer.curve[0];
    double peak = hertz((std::max_element(c, c + Analyzer::bins + 1) - c) / double(Analyzer::bins));
    assert(fabs(10 * log10(yy / xx) - bellGain(band, f, fs)) < .01);
    assert(fabs(peak - f) < .02 * f);
}
static void alignment(int fs) {
    Dsp d;
    d.prepare(fs);
    MicStream mic;
    Analyzer analyzer;
    // Broadband excitation generated on a common time grid. A second
    // recording samples the same source 160 ms later at 44.1 kHz.
    srand48(42);
    Samples noise(40000);
    for (auto &x : noise)
        x = .3 * (drand48() - .5);
    auto sample = [&](double t) {
        if (t < 0)
            return 0.;
        double j = t * 12000.;
        int i = int(j);
        return (i + 1 - j) * noise[i] + (j - i) * noise[i + 1];
    };
    int a = 0;
    for (int i = 0; i < 240; ++i) {
        float x[1024], y[1024], z[441];
        for (int k = 0; k < 441; ++k)
            z[k] = .01 * sample((441 * i + k) / 44100. - .16);
        mic.append(z, 441);
        for (int n = fs / 100; n > 0;) {
            int frames = std::min(n, 512);
            for (int k = 0; k < frames; k++, a++)
                x[k * 2] = x[k * 2 + 1] = sample(a / double(fs));
            d.block(x, y, frames);
            n -= frames;
        }
    }
    analyzer.compute(d.ring, &mic);
    printf("%d Hz, delay %d samples, matched %d\n", fs, analyzer.sync.delay, analyzer.sync.match);
    assert(analyzer.sync.match && abs(analyzer.sync.delay - 7056) < 20);
}
int main() {
    for (int fs : {44100, 48000, 88200, 96000}) {
        routing(fs);
        filter(fs);
        alignment(fs);
    }
}
