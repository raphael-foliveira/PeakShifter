// Offline experiment for #7. Nothing here is linked into the plug-in.
#include "../Dsp.h"
#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace peakshifter;
using Signal = std::vector<double>;

static void check(bool ok, const char* message)
{
    if (!ok) {
        std::fprintf(stderr, "%s\n", message);
        std::exit(1);
    }
}

// A causal stereo gain guard, acting on the recombined wet signal with
// unity output trim. No lookahead. Hold for 2 ms, then recover exponentially.
struct Guard {
    explicit Guard(int rate) : holdFrames(int(std::ceil(0.002 * rate))),
        recovery(-std::expm1(-1.0 / (0.05 * rate))) {}

    double update(double left, double right, double limit)
    {
        const double peak = std::max(std::abs(left), std::abs(right));
        const double required = peak > limit ? limit / peak : 1.0;
        if (remaining > 0) --remaining;
        else scale += recovery * (1.0 - scale);
        if (required < 1 && required <= scale) {
            scale = required;
            remaining = holdFrames;
        }
        return scale;
    }

    int holdFrames, remaining = 0;
    double recovery, scale = 1;
};

// Conventional comparison with identical FIRs and nonlinear path. Filter
// the entire high-rate signal on the way down. Direct offline convolution
// makes this independent of the production circular buffer implementation.
template<int ratio, int latency>
static Signal fullWet(const Signal& x, const Settings& s)
{
    std::array<double, ratio * latency + 1> fir;
    designFir<ratio>(fir);
    Signal up(x.size() * ratio + fir.size()), result(x.size());
    ClipFilter clip;
    FilterState hp, lp;
    double ignored = 0;
    for (size_t i = 0; i < x.size(); ++i) {
        const double sample = applyCut(hp, x[i] * s.drive, s.cuts[0], s.highPass);
        for (size_t k = 0; k < fir.size(); ++k)
            up[i * ratio + k] += sample * ratio * fir[k];
    }
    for (auto& sample : up)
        sample += clip.correction(sample, s, ignored);
    for (size_t i = 0; i < x.size(); ++i) {
        double sum = 0;
        for (size_t k = 0; k < fir.size() && k <= i * ratio; ++k)
            sum += up[i * ratio - k] * fir[k];
        result[i] = applyCut(lp, sum, s.cuts[1], s.lowPass);
    }
    return result;
}

static double db(double a) { return 20 * std::log10(std::max(1e-15, std::abs(a))); }

struct Stats {
    double peak = 0, sum = 0, re = 0, im = 0;
    void add(double y, double phase)
    {
        check(std::isfinite(y), "Nonfinite sample");
        peak = std::max(peak, std::abs(y));
        sum += y;
        re += y * std::cos(phase);
        im += y * std::sin(phase);
    }
};

// Reproduce the issue after a full second of warm-up. The 18 kHz bin
// isolates the folded third harmonic for a 10 kHz sine at 48 kHz.
static void tones(double os, double amount, int hz, double amplitude)
{
    constexpr int rate = 48000;
    auto v = defaults;
    v[oversampling] = os;
    v[bias] = amount;
    Engine e;
    e.prepare(rate);
    e.reset(v);
    const auto s = e.settingsFor(v);
    Signal x(2 * rate), y(x.size());
    for (size_t i = 0; i < x.size(); ++i) {
        x[i] = amplitude * std::sin(2 * pi * hz * i / rate);
        y[i] = e.process(0, x[i]);
    }
    const Signal full = os == 1 ? fullWet<4, 40>(x, s) :
                        os == 0.5 ? fullWet<2, 20>(x, s) : y;
    std::array<Stats, 4> stats {};
    Guard guard(rate);
    for (size_t i = 0; i < x.size(); ++i) {
        const double g = guard.update(y[i], 0, s.limit);
        if (i < rate) continue;
        const double phase = 2 * pi * 18000 * i / rate;
        stats[0].add(y[i], phase);
        stats[1].add(full[i], phase);
        stats[2].add(std::clamp(y[i], -s.limit, s.limit), phase);
        stats[3].add(g * y[i], phase);
    }
    const char* names[] = {"residual", "full", "cap", "guard"};
    for (int k = 0; k < 4; ++k) {
        const auto& a = stats[k];
        std::printf("%d,%.1f,%d,%.2f,%s,%.3f,%.3f,%.3f\n", 1 << int(os * 2), amount,
            hz, amplitude, names[k], db(a.peak), db(2 * std::hypot(a.re, a.im) / rate), db(a.sum / rate));
    }
    check(stats[3].peak <= s.limit + 1e-14, "Guard exceeded threshold");
}

// Exercise the candidate on the real engine, including the output low-pass.
// Apply trim only after guarding, and route bypass around both operations.
struct Counts {
    int runs = 0, residualOver = 0, fullOver = 0, trimOver = 0;
};

static void matrix(int rate, Values v, Counts& counts)
{
    Engine wet, dry;
    wet.prepare(rate);
    dry.prepare(rate);
    wet.reset(v);
    const auto s = wet.settingsFor(v);
    v[bypass] = 1;
    v[output] = normalized(output, 6);
    dry.reset(v);
    const double trim = transferSettings(v).trim;
    Guard guard(rate);
    int delay = 0;
    while (delay < 128 && dry.process(0, delay == 0 ? 1.0 : 0.0) == 0.0) ++delay;
    check(delay < 128, "Missing dry impulse");
    dry.reset(v);
    Signal x(6144);
    unsigned rng = 7;
    for (int i = 0; i < int(x.size()); ++i) {
        const int n = i % 1024;
        rng = 1664525u * rng + 1013904223u;
        switch (i / 1024) {
            case 0: case 1: case 2: {
                const int hz = i < 1024 ? 997 : i < 2048 ? 10000 : 20000;
                x[i] = 1.5 * std::sin(2 * pi * hz * n / rate);
                break;
            }
            case 3: x[i] = n < 256 ? 1.5 * std::sin(2 * pi * 0.49 * n) : 0; break;
            case 4: x[i] = 2.5 * std::exp(-n / 120.0) * (rng / 2147483648.0 - 1); break;
        }
    }
    const auto mode = wet.oversamplingMode();
    const Signal full = mode == Oversampling::x4 ? fullWet<4, 40>(x, s) :
                        mode == Oversampling::x2 ? fullWet<2, 20>(x, s) : Signal{};
    double peak = 0, fullPeak = 0, trimmedPeak = 0;
    for (int i = 0; i < int(x.size()); ++i) {
        const double left = wet.process(0, x[i]);
        const double right = wet.process(1, i > 12 ? -0.9 * x[i - 13] : 0.0);
        const double scale = guard.update(left, right, s.limit);
        peak = std::max(peak, std::abs(left));
        const double reference = full.empty() ? left : full[i];
        check(std::isfinite(reference), "Nonfinite full wet");
        fullPeak = std::max(fullPeak, std::abs(reference));
        trimmedPeak = std::max(trimmedPeak, std::abs(left * scale * trim));
        for (double sample : {left, right}) {
            const double out = sample * scale * trim;
            check(std::abs(out) <= s.limit * trim + 1e-14, "Pre-trim guard violation");
        }
        check(dry.process(0, x[i]) == (i < delay ? 0.0 : x[i - delay]), "Dry alignment");
    }
    ++counts.runs;
    counts.residualOver += peak > s.limit + 1e-14;
    counts.fullOver += fullPeak > s.limit + 1e-14;
    counts.trimOver += trimmedPeak > s.limit + 1e-14;
}

static void releaseProbe()
{
    Guard g(48000);
    const double limit = gain(-1);
    // A 6 dB overshoot in one channel followed by a quiet stereo signal.
    check(std::abs(db(g.update(2 * limit, 0.01, limit)) + 6.0206) < 0.001, "Linked gain");
    for (int n = 1; n <= 4800; ++n) {
        const double scale = g.update(0.01, 0.01, limit);
        if (n == 480 || n == 2400 || n == 4800)
            std::fprintf(stderr, "%d ms after overshoot: %.3f dB\n", n / 48, db(scale));
    }
}

int main()
{
    releaseProbe();
    Counts counts;
    std::puts("OS,Bias,Hz,Amplitude,Path,Peak_dBFS,Bin18k_dBFS,Mean_dBFS");
    for (double os : {0., 0.5, 1.}) {
        for (int hz : {997, 10000, 20000})
            for (double amount : {0., 1.}) tones(os, amount, hz, 1.5);
        tones(os, 0, 20000, 0.01);
        for (int rate : {44100, 48000, 96000, 192000}) {
            for (double curve : {0., 1./3, 2./3, 1.})
                for (double amount : {0., 0.5, 1.})
                    for (bool eq : {false, true}) {
                        auto v = defaults;
                        v[oversampling] = os;
                        v[shape] = curve;
                        v[bias] = amount;
                        if (eq) {
                            v[emphasisOn] = 1;
                            v[aGain] = normalized(aGain, -6);
                            v[bGain] = normalized(bGain, 9);
                            v[hpFreq] = normalized(hpFreq, 80);
                            v[lpFreq] = normalized(lpFreq, 14000);
                        }
                        matrix(rate, v, counts);
                    }
            Engine e;
            auto v = defaults;
            v[oversampling] = os;
            v[bias] = 0.75;
            v[emphasisOn] = 1;
            v[bGain] = normalized(bGain, 6);
            e.prepare(rate);
            e.reset(v);
            Guard g(rate);
            int pulses = 0;
            for (int i = 0; i < 256; ++i) {
                const double y = e.process(0, i == 0 ? 0.01 : 0);
                check(g.update(y, 0, gain(-1)) == 1, "Changed linear signal");
                check(y == 0 || y == 0.01, "Linear impulse residue");
                pulses += y == 0.01;
            }
            check(pulses == 1, "Missing or duplicate linear impulse");
        }
    }
    check(counts.trimOver > 0, "Output trim must be able to exceed the threshold");
    std::fprintf(stderr, "%d runs, left peaks above threshold: residual %d, full %d, guarded 0, guarded +6 dB %d\n",
                 counts.runs, counts.residualOver, counts.fullOver, counts.trimOver);
}
