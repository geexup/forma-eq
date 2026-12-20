#pragma once
// Parameter ownership is separate from the room and from all preset slots.
// Hz, Q in tenths, gain in tenths of a dB. One lock-free command per change.
struct ClubSettings {
    int hz = 65, q10 = 45, db10 = 25;
    bool enabled = false, attacks = true;
    FilterInfo filter() const { return {double(hz), q10 / 10., db10 / 10.}; }
    double gainAt(double f, double fs = 44100.) const { return enabled ? bellGain(filter(), f, fs) : 0.; }
    unsigned pack() const {
        return unsigned(hz) | (unsigned(q10) << 8) | (unsigned(db10) << 16) | (unsigned(enabled) << 24) |
               (unsigned(attacks) << 25);
    }
    static ClubSettings unpack(unsigned v) {
        return {std::clamp(int(v & 255), 50, 85), std::clamp(int((v >> 8) & 255), 30, 60),
                std::clamp(int((v >> 16) & 255), 0, 40), bool(v & (1u << 24)), bool(v & (1u << 25))};
    }
};
struct ClubProcessor {
    std::atomic<unsigned> request{ClubSettings{}.pack()};
    static_assert(std::atomic<unsigned>::is_always_lock_free);
    std::atomic<float> meter{0};
    ClubSettings target{};
    Bell band;
    double rate = 44100., f = 65., q = 4.5, db = 2.5, amount = 0;
    double fast = 0, slow = 0, gate = 0, limitMix = 1, on = 0, attackMode = 1;
    double fastK, slowK, riseK, fallK, releaseK;
    void set(ClubSettings s) { request.store(s.pack(), std::memory_order_relaxed); }
    void reset(double fs) {
        rate = fs;
        target = ClubSettings{};
        set(target);
        meter = 0;
        band = Bell{};
        fast = slow = gate = on = 0;
        limitMix = attackMode = 1;
        auto k = [&](double ms) { return 1. - exp(-1000. / (rate * ms)); };
        fastK = k(9);
        slowK = k(98);
        riseK = k(4);
        fallK = k(15);
        releaseK = k(95);
        auto b = target.filter();
        f = b.freq;
        q = b.q;
        db = b.gain;
        design();
    }
    void design() {
        // Unit-peak band pass. Adding (A^2 - 1) times its output realizes
        // exactly the peaking EQ used by bellGain when the gate is open.
        double A = pow(10., db / 40.), w = 2 * M_PI * f / rate, alpha = sin(w) / (2 * q * A);
        band.b0 = alpha / (1 + alpha);
        band.b1 = 0;
        band.b2 = -band.b0;
        band.a1 = -2 * cos(w) / (1 + alpha);
        band.a2 = (1 - alpha) / (1 + alpha);
        amount = A * A - 1;
    }
    void beginBlock() { target = ClubSettings::unpack(request.load(std::memory_order_relaxed)); }
    void advance() {
        auto b = target.filter();
        if (f == b.freq && q == b.q && db == b.gain)
            return;
        auto move = [](double x, double y) { return fabs(y - x) < .0001 ? y : x + .035 * (y - x); };
        f = move(f, b.freq);
        q = move(q, b.q);
        db = move(db, b.gain);
        design();
    }
    // Keep the sidechain warm even in bypass so enabling it on a sustained
    // note doesn't misidentify that note as a new kick. No audio lookahead.
    inline double process(double audio[2], double mix) {
        double left = band.process(audio[0], 0), right = band.process(audio[1], 1);
        double energy = .5 * (left * left + right * right);
        fast += (energy - fast) * fastK;
        slow += (energy - slow) * slowK;
        double transient = std::clamp((fast / (slow + 1.e-8) - 1.32) / .93, 0., 1.);
        gate += (transient - gate) * (transient > gate ? riseK : fallK);
        if (gate < 1.e-4)
            gate = 0;
        // 25 ms crossfades on both switches, with linked dynamics for L/R.
        const double step = 40. / rate;
        on += std::clamp(double(target.enabled) - on, -step, step);
        attackMode += std::clamp(double(target.attacks) - attackMode, -step, step);
        double m = amount * on * mix * (1. - attackMode * (1. - gate));
        limitMix += (1. - limitMix) * releaseK;
        if (m <= 0)
            return 0;
        // Restrict only the added component on peaks. Never change preset trim,
        // duck the rest of the music, or add latency to the A path.
        double add[2] = {m * left, m * right};
        for (int c = 0; c < 2; c++) {
            double d = add[c], x = audio[c];
            if (d > 0 && x + d * limitMix > .995)
                limitMix = std::max(0., (.995 - x) / d);
            if (d < 0 && x + d * limitMix < -.995)
                limitMix = std::max(0., (-.995 - x) / d);
        }
        audio[0] += add[0] * limitMix;
        audio[1] += add[1] * limitMix;
        return m * limitMix;
    }
};
