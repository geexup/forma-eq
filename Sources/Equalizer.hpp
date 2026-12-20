#pragma once
#include <cmath>
#include <memory>
#include <atomic>
#include <algorithm>
struct Bell {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, s1[2] = {}, s2[2] = {};
    void design(double rate, double freq, double Q, double db) {
        double A = pow(10., db / 40.), w = 2 * M_PI * freq / rate, alpha = sin(w) / (2 * Q),
               a0 = 1 + alpha / A;
        b0 = (1 + alpha * A) / a0;
        b1 = a1 = -2 * cos(w) / a0;
        b2 = (1 - alpha * A) / a0;
        a2 = (1 - alpha / A) / a0;
    }
    inline double process(double x, int i) {
        double y = x * b0 + s1[i];
        s1[i] = x * b1 - y * a1 + s2[i];
        s2[i] = x * b2 - y * a2;
        return y;
    }
};
struct FilterInfo {
    double freq, q, gain;
};
#include <cstring>
#include <cstdint>
static constexpr int limit = 6, defaultRoomBands = 12, baseCount = 18, filterCount = baseCount + limit;
static constexpr int roomBands(int value) {
    return value == 6 || value == baseCount ? value : defaultRoomBands;
}
static constexpr FilterInfo eqSettings[limit] = {{82, 1.3, -5.5}, {162, 1.65, -3.5}, {500, 1, 0},
                                                 {1200, 1, 0},    {3500, 1, 0},      {10000, 1, 0}};
static double bellGain(const FilterInfo &i, double f, double fs = 44100.) {
    if (!i.gain)
        return 0;
    double a = pow(10., i.gain / 40.), w = 2 * M_PI * i.freq / fs, alpha = sin(w) / (2 * i.q),
           x = 2 * M_PI * f / fs;
    double v = cos(x) - cos(w), u = sin(x) * alpha;
    return 10. * log10((v * v + u * u * a * a) / (v * v + u * u / (a * a)));
}
#include "Club.hpp"
struct Ring {
    static constexpr unsigned mask = 262143;
    double sampleRate = 44100.;
    using Frame = std::atomic<uint64_t>;
    std::unique_ptr<Frame[]> lr[2]{std::make_unique<Frame[]>(mask + 1), std::make_unique<Frame[]>(mask + 1)};
    std::atomic<unsigned> cursor{0};
    static_assert(std::atomic<uint64_t>::is_always_lock_free);
    inline void write(unsigned p, int ch, const float *s) {
        uint64_t v;
        memcpy(&v, s, 8);
        lr[ch][p & mask].store(v, std::memory_order_relaxed);
    }
    inline void read(unsigned p, int ch, float *s) const {
        uint64_t v = lr[ch][p & mask].load(std::memory_order_relaxed);
        memcpy(s, &v, 8);
    }
    void clear() {
        cursor = 0;
        for (auto &channel : lr)
            for (unsigned i = 0; i <= mask; i++)
                channel[i].store(0, std::memory_order_relaxed);
    }
};
struct Dsp {
    ClubProcessor club;
    Bell bands[filterCount];
    FilterInfo current[filterCount];
    std::atomic<double> freq[filterCount], gain[filterCount], q[filterCount], trimGoal{1};
    double mix = 0., speed = .001, trim = 1.;
    std::atomic<int> selected{0};
    std::atomic<int> error{0}, running{0}, heard{0}, clamps{0};
    Ring ring;
    void set(int j, FilterInfo s) {
        freq[j] = s.freq;
        q[j] = s.q;
        gain[j] = s.gain;
    }
    void prepare(double rate) {
        ring.sampleRate = rate;
        club.reset(rate);
        mix = 0.;
        speed = 1. / (.045 * rate);
        trim = 1.;
        trimGoal = 1.;
        for (int j = 0; j < filterCount; j++) {
            auto s = j < limit ? eqSettings[j] : FilterInfo{500, 1, 0};
            set(j, s);
            current[j] = s;
            bands[j] = Bell{};
            bands[j].design(rate, s.freq, s.q, s.gain);
        }
        selected = 0;
        error = 0;
        running = 0;
        heard = 0;
        clamps = 0;
        ring.clear();
    }
    static double smooth(double now, double end) {
        return std::abs(end - now) < .00001 ? end : now + .049 * (end - now);
    }
    inline void advance() {
        for (int j = 0; j < filterCount; j++) {
            auto &p = current[j];
            double f = freq[j], Q = q[j], g = gain[j];
            if (p.freq == f && p.q == Q && p.gain == g)
                continue;
            if (p.gain == 0) {
                p.freq = f;
                p.q = Q;
            } else {
                p.freq = smooth(p.freq, f);
                p.q = smooth(p.q, Q);
            }
            p.gain = smooth(p.gain, g);
            bands[j].design(ring.sampleRate, p.freq, p.q, p.gain);
        }
    }
    inline void block(const float *src, float *dst, unsigned frames) {
        club.beginBlock();
        double activity = 0;
        double maxin = 0.;
        double goal = selected.load() ? 1. : 0.;
        int clips = 0;
        unsigned pos = ring.cursor.load(std::memory_order_relaxed);
        double g = trimGoal.load();
        for (unsigned n = 0; n < frames; n++) {
            if (((pos + n) & 31) == 0) {
                advance();
                club.advance();
            }
            mix += std::clamp(goal - mix, -speed, speed);
            trim += (g - trim) * (g < trim ? .006 : .00055);
            ring.write(pos + n, 0, src + 2 * n);
            double audio[2];
            for (int c = 0; c < 2; c++) {
                const int k = 2 * n + c;
                double x = src[k];
                if (!std::isfinite(x))
                    x = 0.;
                maxin = std::max(maxin, fabs(x));
                double y = x;
                for (int j = limit; j < filterCount; j++)
                    y = bands[j].process(y, c);
                for (int j = 0; j < limit; j++)
                    y = bands[j].process(y, c);
                audio[c] = x + (y * trim - x) * mix;
            }
            activity = std::max(activity, club.process(audio, mix));
            for (int c = 0; c < 2; c++) {
                const int k = 2 * n + c;
                double z = audio[c];
                if (fabs(z) > 1)
                    clips++;
                dst[k] = (float)std::clamp(z, -1., 1.);
            }
            ring.write(pos + n, 1, dst + 2 * n);
        }
        club.meter.store(float(activity), std::memory_order_relaxed);
        ring.cursor.store(pos + frames, std::memory_order_release);
        if (clips > 0)
            clamps += clips;
        if (maxin > .00002)
            heard++;
        running++;
    }
};
