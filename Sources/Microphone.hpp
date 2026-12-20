#pragma once
#include "Room.hpp"
#include <memory>
struct MicStream {
    static constexpr unsigned mask = 131071;
    std::atomic<float> data[mask + 1]{};
    std::atomic<unsigned> cursor{0};
    std::atomic<bool> bad{false};
    void append(const float *p, unsigned n, unsigned step = 1) {
        unsigned first = cursor.load(std::memory_order_relaxed);
        for (unsigned k = 0; k < n; k++) {
            float x = p[k * step];
            data[(first + k) & mask].store(std::isfinite(x) ? x : 0, std::memory_order_relaxed);
        }
        cursor.store(first + n, std::memory_order_release);
    }
    float at(unsigned p) const { return data[p & mask].load(std::memory_order_relaxed); }
    unsigned end() const { return cursor.load(std::memory_order_acquire); }
};
struct Sync {
    unsigned last = 0;
    int delay = 0, misses = 0;
    bool match = false;
    FFT a{16}, b{16};
    void reset() {
        last = delay = misses = 0;
        match = false;
        a.clear();
        b.clear();
    }
    // Positive lag means the reference spectrum must be read from earlier DSP frames.
    bool detect(const Ring &r, unsigned out, const MicStream &m, unsigned mic) {
        constexpr int n = 65536, active = 19000;
        const double ratio = r.sampleRate / rate;
        if (out < unsigned(ceil(n * ratio)) || mic < active || mic - last < rate * 0.8)
            return match;
        last = mic;
        a.clear();
        b.clear();
        double e1 = 0, e2 = 0;
        for (int j = 0; j < n; j++) {
            // Only the delay detector needs the reference on the 44.1 kHz measurement clock.
            double back = 1 + (n - j - 1) * ratio;
            unsigned k = (unsigned)back;
            float lr[2];
            r.read(out - k, 1, lr);
            float v = .5f * (lr[0] + lr[1]);
            if (back > k) {
                r.read(out - k - 1, 1, lr);
                v += (.5f * (lr[0] + lr[1]) - v) * (back - k);
            }
            a.r[j] = v;
            e1 += v * v;
            if (j >= n - active) {
                float u = m.at(mic - n + j);
                b.r[j] = u;
                e2 += u * u;
            }
        }
        if (e1 < .003 || e2 < .0000005) {
            if (++misses >= 3)
                match = false;
            return match;
        }
        a.run();
        b.run();
        double mx = 0;
        for (int j = 0; j < n; j++) {
            double f = std::min(j, n - j) * double(rate) / n;
            if (f < 230 || f > 5200) {
                a.r[j] = a.i[j] = 0;
                continue;
            }
            double weight = 1. / (sqrt(a.mag2(j) * b.mag2(j)) + 0.00005 * sqrt(e1 * e2));
            double re = (a.r[j] * b.r[j] + a.i[j] * b.i[j]) * weight;
            double im = (a.r[j] * b.i[j] - a.i[j] * b.r[j]) * weight;
            a.r[j] = re;
            a.i[j] = im;
        }
        a.run(true);
        int peak = 0;
        double rms = 0;
        for (int j = 0; j < 41000; j++) {
            double v = std::abs(a.r[j]);
            rms += v * v;
            if (v > mx) {
                mx = v;
                peak = j;
            }
        }
        if (mx > 9 * sqrt(rms / 41000.) && mx > .002) {
            delay = peak;
            match = true;
            misses = 0;
        } else if (++misses >= 3)
            match = false;
        return match;
    }
};
