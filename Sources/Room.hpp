#pragma once
#include "Equalizer.hpp"

#include <vector>
#include <array>
#include <numeric>
#include <Accelerate/Accelerate.h>
using Samples = std::vector<float>;
struct FFT {
    int n, lg;
    FFTSetup plan;
    Samples r, i;
    FFT(int power) : n(1 << power), lg(power), plan(vDSP_create_fftsetup(power, kFFTRadix2)), r(n), i(n) {}
    ~FFT() { vDSP_destroy_fftsetup(plan); }
    FFT(const FFT &) = delete;
    void run(bool inverse = false) {
        DSPSplitComplex z = {r.data(), i.data()};
        vDSP_fft_zip(plan, &z, 1, lg, inverse ? FFT_INVERSE : FFT_FORWARD);
        if (inverse) {
            float k = 1.f / n;
            vDSP_vsmul(r.data(), 1, &k, r.data(), 1, n);
        }
    }
    float mag2(int j) const { return r[j] * r[j] + i[j] * i[j]; }
    void clear() {
        std::fill(r.begin(), r.end(), 0);
        std::fill(i.begin(), i.end(), 0);
    }
};
static double median(std::vector<double> v) {
    if (v.empty())
        return 0;
    std::sort(v.begin(), v.end());
    return (v[v.size() / 2] + v[(v.size() - 1) / 2]) * .5;
}
constexpr int rate = 44100, bandsN = 49;
static double fc(int j) {
    return 1000. * exp2((j - 27) / 6.);
}
struct Reading {
    double db = -180, snr = -180;
};
struct Pass {
    Reading band[bandsN];
    double delay = 0, quality = 0;
};
struct Room {
    Pass passes[2];
    double db[bandsN] = {}, ref = 0, delay = 0;
    bool good[bandsN] = {};
    int total = 0;
    FilterInfo filters[baseCount] = {};
    Room() {
        for (auto &filter : filters)
            filter = {500, 1, 0};
    }
    bool prepare() {
        total = 0;
        std::vector<double> refs;
        for (int k = 0; k < bandsN; k++) {
            auto a = passes[0].band[k], b = passes[1].band[k];
            good[k] = std::min(a.snr, b.snr) >= 12 && fabs(a.db - b.db) < 3 && fc(k) >= 50 &&
                      fc(k) <= 10000 && std::isfinite(a.db + b.db);
            db[k] = .5 * (a.db + b.db);
            if (good[k]) {
                total++;
                if (fc(k) >= 300 && fc(k) <= 2500)
                    refs.push_back(db[k]);
            }
        }
        if (refs.size() < 8 || total < 20)
            return false;
        ref = median(refs);
        for (double &d : db)
            d -= ref;
        fit();
        return true;
    }
    double correction(double f, double depth = 1, double fs = 44100.) const {
        double sum = 0;
        for (auto b : filters) {
            b.gain *= depth;
            sum += bellGain(b, f, fs);
        }
        return sum;
    }
    // Only model repeatable energy. Fit wide cuts above the bass range, leave nulls and edges alone.
    void fit(int requested = defaultRoomBands) {
        // Keep the original twelve bands in their original slots so switching
        // density never sweeps a filter center across the audible range.
        const int active = roomBands(requested);
        static constexpr double c[baseCount] = {78,   88,   122,  158, 190, 306, 488, 840,  1450,
                                                2360, 4120, 6500, 64,  106, 250, 640, 1110, 3200};
        static constexpr double q[baseCount] = {1.45, 3.8,  2.4,  2.8, 4.0, 2.1, 2.3, 1.35, 1.15,
                                                1.1,  1.12, 1.20, 3.1, 3.5, 2.8, 2.1, 1.9,  1.8};
        double w[bandsN]{}, target[bandsN]{}, pred[bandsN]{};
        for (int k = 0; k < bandsN; k++) {
            double f = fc(k);
            if (!good[k] || f < 60 || f > 8050) {
                w[k] = .3;
                continue;
            }
            double s = 0, n = 0, sd = f < 220 ? .57 : (f < 650 ? .86 : 1.75);
            for (int l = 0; l < bandsN; l++)
                if (good[l]) {
                    double weight = exp(-.5 * pow((l - k) / sd, 2));
                    s += weight * db[l];
                    n += weight;
                }
            target[k] = std::clamp(-s / n, f < 215 ? -18. : -6., f > 500 && f < 5000 ? 1.5 : 0.);
            w[k] = 1;
        }
        for (int j = 0; j < baseCount; j++)
            filters[j] = {c[j], q[j], 0};
        // For six bands use broad, spaced filters covering the same range.
        auto enabled = [active](int j) {
            if (active == 6)
                return j == 0 || j == 3 || j == 5 || j == 7 || j == 9 || j == 11;
            return j < active;
        };
        // Coordinate descent on the actual biquad transfer functions in dB.
        for (int iter = 0; iter < 10; iter++)
            for (int j = 0; j < baseCount; j++) {
                if (!enabled(j))
                    continue;
                auto &b = filters[j];
                auto v = b;
                double n = 0, d = .07;
                v.gain = 1;
                for (int k = 0; k < bandsN; k++) {
                    double basis = bellGain(v, fc(k));
                    n += w[k] * basis * (target[k] - pred[k] + bellGain(b, fc(k)));
                    d += w[k] * basis * basis;
                }
                double upper = b.freq < 230 || b.freq > 5000 ? 0. : 1.5;
                v.gain = std::clamp(n / d, b.freq < 220 ? -12. : -6., upper);
                for (int k = 0; k < bandsN; k++)
                    pred[k] += bellGain(v, fc(k)) - bellGain(b, fc(k));
                b = v;
            }
        double scale = 1;
        for (int k = 0; k < 320; k++) {
            double g = correction(20 * pow(1000, k / 319.));
            if (g > 2)
                scale = std::min(scale, 2 / g);
            if (g < -18)
                scale = std::min(scale, -18 / g);
        }
        for (auto &b : filters)
            b.gain *= scale;
    }
};
constexpr int chirpSize = rate * 6, lead = rate, interval = rate * 7,
              toneSize = lead + interval + chirpSize + rate * 3 / 2;
static Samples makeSweep(int level) {
    Samples tone(toneSize);
    double gain = pow(10., level / 20.), k = 6. / log(15000. / 29.);
    for (int i = 0; i < chirpSize; i++) {
        double t = i / (double)rate, fade = std::min(1., std::min(t, 6 - t) / .10);
        double v = gain * sin(2 * M_PI * 29 * k * expm1(t / k)) * pow(sin(fade * M_PI / 2), 2);
        tone[lead + i] = tone[lead + interval + chirpSize - 1 - i] = v;
    }
    for (int p : {lead, lead + interval})
        for (int j = 0; j < rate * .56; j++) {
            double t = j / (double)rate;
            tone[p - int(.57 * rate) + j] =
                gain * .06 * sin(2 * M_PI * 370 * t) * pow(sin(M_PI * t / .56), 2);
        }
    return tone;
}
static Pass extract(const Samples &y, const Samples &tone, int start) {
    Pass result;
    FFT x(20), mic(20);
    int n = x.n;
    int base = start - rate / 5;
    int count = std::min((int)y.size() - base, chirpSize + int(rate * 1.52));
    if (count < chirpSize)
        return result;
    std::copy_n(y.data() + base, count, mic.r.data());
    std::copy_n(tone.data() + start, chirpSize, x.r.data());
    x.run();
    mic.run();
    double high = 0;
    for (int k = 1; k < n / 2; k++)
        high = std::max(high, (double)x.mag2(k));
    for (int k = 0; k < n; k++) {
        double f = std::min(k, n - k) * (double)rate / n;
        double den = x.mag2(k) + high * 1e-6 + 1e-22;
        double re = (mic.r[k] * x.r[k] + mic.i[k] * x.i[k]) / den,
               im = (mic.i[k] * x.r[k] - mic.r[k] * x.i[k]) / den;
        x.r[k] = re;
        x.i[k] = im;
        mic.r[k] = f > 250 && f < 4200 ? re : 0;
        mic.i[k] = f > 250 && f < 4200 ? im : 0;
    }
    mic.run(true);
    int best = 0;
    double peak = 0, power = 0;
    for (int i = 0; i < rate * 1.35; i++) {
        double a = fabs(mic.r[i]);
        power += a * a;
        if (a > peak) {
            best = i;
            peak = a;
        }
    }
    result.delay = (double)best / rate - .20;
    result.quality = peak / sqrt(1e-24 + power / (rate * 1.35));
    x.run(true);
    FFT tmp(16);
    std::array<double, bandsN> sig{}, noise{};
    for (double offset : {0., -.48, .45}) {
        tmp.clear();
        for (int j = -int(.048 * rate); j < int(.34 * rate); j++) {
            double sec = j / (double)rate,
                   taper = std::clamp(std::min((sec + .048) / .03, (.34 - sec) / .13), 0., 1.);
            tmp.r[j + int(.048 * rate)] =
                x.r[(best + j + int(offset * rate) + n) % n] * pow(sin(taper * M_PI / 2), 2);
        }
        tmp.run();
        for (int j = 0; j < bandsN; j++) {
            double bin = fc(j) * tmp.n / rate;
            int lo = round(bin / exp2(1. / 12)), hi = round(bin * exp2(1. / 12));
            double v = 0;
            for (int k = lo; k < hi; k++)
                v += tmp.mag2(k);
            v /= hi - lo;
            if (offset == 0)
                sig[j] = v;
            else
                noise[j] += .5 * v;
        }
    }
    for (int j = 0; j < bandsN; j++)
        result.band[j] = {10 * log10(std::max(1e-18, sig[j] - noise[j])),
                          10 * log10((sig[j] + 1e-20) / (noise[j] + 1e-20))};
    return result;
}
static int measure(Room &result, const Samples &y, const Samples &tone) {
    if (y.size() < toneSize - rate / 4 || tone.size() != toneSize)
        return 1;
    for (float x : y)
        if (!std::isfinite(x) || fabs(x) > .89)
            return 2;
    for (int i = 0; i < 2; i++) {
        auto &p = result.passes[i];
        p = extract(y, tone, lead + interval * i);
        if (p.quality < 9 || p.delay < -.10 || p.delay > 1.10)
            return 3;
    }
    auto &a = result.passes[0], &b = result.passes[1];
    if (fabs(a.delay - b.delay) > .060 || !result.prepare())
        return 4;
    result.delay = .5 * (a.delay + b.delay);
    return 0;
}
