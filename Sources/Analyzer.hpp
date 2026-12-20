#pragma once
#include "Microphone.hpp"
static double hertz(double t) {
    return 20 * pow(1000, t);
}
static double xval(double f) {
    return log(f / 20.) / log(1000.);
}
struct Analyzer {
    static constexpr int bins = 320, N = 8192, lg = 13;
    FFTSetup plan = vDSP_create_fftsetup(lg, kFFTRadix2);
    float win[N], re[N], im[N], power[N / 2], left[N], right[N], curve[3][bins + 1], peak[3]{};
    float norm;
    unsigned previous = 0, mPrev = 0;
    Sync sync;
    bool normalized = true, hasOffset = false;
    double offset = 0;
    Analyzer() {
        vDSP_hann_window(win, N, vDSP_HANN_DENORM);
        float sum = 0;
        vDSP_sve(win, 1, &sum, N);
        norm = 2 / (sum * sum);
        reset();
    }
    ~Analyzer() { vDSP_destroy_fftsetup(plan); }
    void resetMic() {
        sync.reset();
        mPrev = 0;
        hasOffset = false;
        offset = 0;
        std::fill_n(curve[2], bins + 1, -96.f);
        peak[2] = -96;
        for (auto p : {left, right, re, im})
            std::fill_n(p, N, 0.f);
        std::fill_n(power, N / 2, 0.f);
    }
    void reset() {
        resetMic();
        for (auto &c : curve)
            for (float &v : c)
                v = -96;
        peak[0] = peak[1] = -96;
        previous = 0;
    }
    void plot(int channel, int scan, double fs = rate) {
        float pk = 0;
        for (int n = N - scan; n < N; n++)
            pk = std::max(pk, std::max(fabsf(left[n]), fabsf(right[n])));
        peak[channel] = std::max(peak[channel] - .65f, 20 * log10f(std::max(.00001585f, pk)));
        memset(power, 0, sizeof(power));
        for (float *v : {left, right}) {
            if (channel == 2 && v == right)
                break;
            vDSP_vmul(v, 1, win, 1, re, 1, N);
            memset(im, 0, sizeof(im));
            DSPSplitComplex z = {re, im};
            vDSP_fft_zip(plan, &z, 1, lg, FFT_FORWARD);
            float weight = channel == 2 ? 2 * norm : norm;
            for (int k = 1; k < N / 2; k++)
                power[k] += weight * (re[k] * re[k] + im[k] * im[k]);
        }
        for (int i = 0; i <= bins; i++) {
            double k = hertz(i / (double)bins) * N / fs;
            int a = int(k);
            float m = power[a] * (a + 1 - k) + power[a + 1] * (k - a);
            int l = ceil(hertz((i - .6) / bins) * N / fs), u = floor(hertz((i + .6) / bins) * N / fs);
            for (int j = l; j <= u; j++)
                m = std::max(m, power[j]);
            float v = std::clamp(10 * log10f(m + 1e-12f), channel == 2 ? -130.f : -96.f, 0.f);
            float &last = curve[channel][i];
            last += (v - last) * (v > last ? .72f : .17f);
        }
    }
    double micLevel(int idx) const { return curve[2][idx] + (normalized && hasOffset ? offset : 0); }
    void compute(const Ring &r, const MicStream *mic = nullptr, bool running = true, bool allowSync = true) {
        unsigned end = r.cursor.load(std::memory_order_acquire), m = mic ? mic->end() : 0;
        if (mic && running && allowSync)
            sync.detect(r, end, *mic, m);
        if (mic && m != mPrev) {
            for (int i = 0; i < N; i++)
                left[i] = right[i] = mic->at(m - N + i);
            plot(2, std::min((unsigned)N, m - mPrev));
            mPrev = m;
        }
        if (!running || previous == end)
            return;
        unsigned scan = std::min((unsigned)N, end - previous);
        previous = end;
        for (int channel = 0; channel < 2; channel++) {
            unsigned delayed =
                end -
                ((mic && allowSync && sync.match) ? unsigned(round(sync.delay * r.sampleRate / rate)) : 0);
            for (int n = 0; n < N; n++) {
                float s[2];
                r.read(delayed - N + n, channel, s);
                left[n] = s[0];
                right[n] = s[1];
            }
            plot(channel, scan, r.sampleRate);
        }
        if (mic && allowSync && sync.match && peak[1] > -54 && peak[2] > -82) {
            std::vector<double> diff;
            for (int j = 0; j <= bins; j++) {
                double f = hertz(j / (double)bins);
                if (f > 350 && f < 2400 && curve[1][j] > -62 && curve[2][j] > -96)
                    diff.push_back(curve[1][j] - curve[2][j]);
            }
            if (diff.size() >= 26) {
                auto d = std::clamp(median(diff), -18., 54.);
                offset = hasOffset ? (.986 * offset + .014 * d) : d;
                hasOffset = true;
            }
        }
    }
};
