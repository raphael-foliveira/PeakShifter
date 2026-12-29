#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace peakshifter {

enum Parameter : unsigned {
    emphasis, threshold, frequency, output, bypass, oversampling, shape,
    eqMode, aType, aGain, aFreq, aQ, bType, bGain, bFreq, bQ,
    hpOn, hpFreq, lpOn, lpFreq, emphasisOn, inputGain, knee, showCurve, bias, zeroLatency, parameterCount
};
constexpr double pi = 3.14159265358979323846;
constexpr double bandGainLimitDb = 24.0;
inline double fromLog(double n, double lo, double hi) { return lo * std::pow(hi / lo, n); }
inline double toLog(double x, double lo, double hi) { return std::log(std::max(lo, x) / lo) / std::log(hi / lo); }
inline const std::array<double, parameterCount> defaults {
    6.0 / 18.0, 35.0 / 36.0, 0.5041489057958163, 0.5, 0.0, 1.0, 0.0,
    1.0, 1.0 / 3.0, 0.5, toLog(250, 20, 20000), toLog(std::sqrt(0.5), 0.25, 8),
    1.0, 0.5, toLog(3500, 20, 20000), toLog(std::sqrt(0.5), 0.25, 8),
    0.0, 0.0, 0.0, 1.0, 0.0, 0.5, 0.25, 0.0, 0.0, 0.0
};

inline bool cutEnabled(unsigned id, double value)
{
    return id == hpFreq ? value > 0.0 : value < 1.0;
}

enum class Oversampling : unsigned { off, x2, x4 };

inline Oversampling modeFor(double value)
{
    return static_cast<Oversampling>(std::lround(2.0 * std::clamp(value, 0.0, 1.0)));
}

inline unsigned latencyFor(Oversampling mode)
{
    switch (mode) {
        case Oversampling::off: return 0;
        case Oversampling::x2:  return 20;
        case Oversampling::x4:  return 40;
    }
    return 0;
}

inline double plain(unsigned id, double normalized)
{
    switch (id) {
        case bias: case knee: return normalized * 100.0;
        case emphasis:  return normalized * 18.0;
        case threshold: return normalized * 36.0 - 36.0;
        case frequency: return 1000.0 * std::pow(12.0, normalized);
        case inputGain: return normalized * 48.0 - 24.0;
        case output:    return normalized * 24.0 - 12.0;
        case aGain: case bGain: return (2.0 * normalized - 1.0) * bandGainLimitDb;
        case aFreq: case bFreq: return fromLog(normalized, 20, 20000);
        case aQ: case bQ:       return fromLog(normalized, 0.25, 8);
        case hpFreq:            return fromLog(normalized, 20, 2000);
        case lpFreq:            return fromLog(normalized, 1000, 20000);
        default:        return normalized >= 0.5 ? 1.0 : 0.0;
    }
}

inline double normalized(unsigned id, double value)
{
    switch (id) {
        case bias: case knee: return value / 100.0;
        case emphasis:  return value / 18.0;
        case threshold: return (value + 36.0) / 36.0;
        case frequency: return std::log(std::max(1000.0, value) / 1000.0) / std::log(12.0);
        case inputGain: return (value + 24.0) / 48.0;
        case output:    return (value + 12.0) / 24.0;
        case aGain: case bGain: return (value / bandGainLimitDb + 1.0) * 0.5;
        case aFreq: case bFreq: return toLog(value, 20, 20000);
        case aQ: case bQ:       return toLog(value, 0.25, 8);
        case hpFreq:            return toLog(value, 20, 2000);
        case lpFreq:            return toLog(value, 1000, 20000);
        default:        return value >= 0.5 ? 1.0 : 0.0;
    }
}

inline double gain(double db) { return std::pow(10.0, db / 20.0); }

enum class BandType : unsigned { off, lowShelf, bell, highShelf };

struct BandParameters { Parameter type, gain, frequency, q; };
constexpr std::array<BandParameters, 2> bands {{{aType, aGain, aFreq, aQ}, {bType, bGain, bFreq, bQ}}};
inline BandType bandType(double value) { return static_cast<BandType>(std::lround(3.0 * value)); }

struct Biquad {
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;

    Biquad inverse() const
    {
        const double scale = 1.0 / b0;
        return {scale, a1 * scale, a2 * scale, b1 * scale, b2 * scale};
    }
};

inline Biquad shelfSection(double rate, double hz, double db, double q, bool low)
{
    // Bilinear shelf with equal pole and zero Q. The midpoint stays at db/2.
    const double A = std::sqrt(gain(db));
    const double k = std::tan(pi * hz / rate);
    const double damping = std::sqrt(A) * k / q;
    const double lo = low ? A : 1.0;
    const double hi = low ? 1.0 : A;
    const double num = lo * k * k;
    const double den = hi * k * k;
    const double scale = 1.0 / (lo + den + damping);
    return {A * (hi + num + damping) * scale, 2.0 * A * (num - hi) * scale,
            A * (hi + num - damping) * scale, 2.0 * (den - lo) * scale,
            (lo + den - damping) * scale};
}

inline Biquad bellSection(double rate, double hz, double db, double q)
{
    // Robert Bristow-Johnson's Audio EQ Cookbook peaking section.
    const double omega = 2.0 * pi * hz / rate;
    const double A = std::sqrt(gain(db));
    const double alpha = std::sin(omega) / (2.0 * q);
    const double scale = 1.0 / (1.0 + alpha / A);
    const double mid = -2.0 * std::cos(omega) * scale;
    return {(1.0 + alpha * A) * scale, mid, (1.0 - alpha * A) * scale,
            mid, (1.0 - alpha / A) * scale};
}

inline double responseDb(const Biquad& section, double rate, double hz)
{
    const double u = 2.0 * pi * hz / rate;
    const double c1 = std::cos(u), c2 = std::cos(2.0 * u);
    const double s1 = std::sin(u), s2 = std::sin(2.0 * u);
    const double num = std::hypot(section.b0 + section.b1 * c1 + section.b2 * c2,
                                 section.b1 * s1 + section.b2 * s2);
    const double den = std::hypot(1.0 + section.a1 * c1 + section.a2 * c2,
                                 section.a1 * s1 + section.a2 * s2);
    return 20.0 * std::log10(std::max(num / den, 1e-12));
}

using Values = std::array<double, parameterCount>;
constexpr unsigned normalLatency = 40;

inline Oversampling effectiveMode(const Values& values)
{
    return values[zeroLatency] >= 0.5 ? Oversampling::off : modeFor(values[oversampling]);
}

inline unsigned reportedLatency(const Values& values)
{
    return values[zeroLatency] >= 0.5 ? 0 : normalLatency;
}

inline void migrateQuickShelf(Values& values)
{
    values[eqMode] = defaults[eqMode];
    values[aType] = defaults[aType];
    values[aGain] = defaults[aGain];
    values[aFreq] = defaults[aFreq];
    values[aQ] = defaults[aQ];
    values[bType] = defaults[bType];
    values[bGain] = normalized(bGain, plain(emphasis, values[emphasis]));
    values[bFreq] = normalized(bFreq, plain(frequency, values[frequency]));
    values[bQ] = defaults[bQ];
}

// The 5 Hz bias DC estimate can still be decaying after Bias is automated
// back to zero. Do not make the host's advertised tail depend on the knob;
// a host can cache getTailSamples() and stop rendering an instance early.
inline double tailSeconds(const Values& values)
{
    const bool resonant = values[emphasisOn] >= 0.5 &&
        (bandType(values[aType]) != BandType::off || bandType(values[bType]) != BandType::off);
    return resonant ? 4.0 : 1.0;
}

struct EmphasisFilters {
    std::array<Biquad, 2> sections;
    double rate;
};

inline EmphasisFilters emphasisFilters(double rate, Oversampling mode, const Values& values)
{
    const double internalRate = rate * (1 << static_cast<unsigned>(mode));
    const double maxHz = 0.45 * rate;
    EmphasisFilters filters {{}, internalRate};
    if (values[emphasisOn] < 0.5)
        return filters;
    for (unsigned i = 0; i < bands.size(); ++i) {
        const auto ids = bands[i];
        const auto type = bandType(values[ids.type]);
        const double hz = std::min(plain(ids.frequency, values[ids.frequency]), maxHz);
        const double db = plain(ids.gain, values[ids.gain]);
        const double q = plain(ids.q, values[ids.q]);
        if (type == BandType::bell)
            filters.sections[i] = bellSection(internalRate, hz, db, q);
        else if (type != BandType::off)
            filters.sections[i] = shelfSection(internalRate, hz, db, q, type == BandType::lowShelf);
    }
    return filters;
}

inline Biquad cutSection(double rate, double hz, bool highPass)
{
    // Two-pole Butterworth, with a -3 dB corner.
    const double k = std::tan(pi * std::min(hz, 0.45 * rate) / rate);
    const double scale = 1.0 / (1.0 + std::sqrt(2.0) * k + k * k);
    const double b0 = highPass ? scale : k * k * scale;
    return {b0, (highPass ? -2.0 : 2.0) * b0, b0, 2.0 * (k * k - 1.0) * scale,
            (1.0 - std::sqrt(2.0) * k + k * k) * scale};
}

inline std::array<Biquad, 2> cutFilters(double rate, const Values& values)
{
    return {cutSection(rate, plain(hpFreq, values[hpFreq]), true),
            cutSection(rate, plain(lpFreq, values[lpFreq]), false)};
}

struct FilterState {
    double s1 = 0.0, s2 = 0.0;

    double process(double sample, const Biquad& coeffs)
    {
        const double value = coeffs.b0 * sample + s1;
        s1 = coeffs.b1 * sample - coeffs.a1 * value + s2;
        s2 = coeffs.b2 * sample - coeffs.a2 * value;
        return value;
    }

    void clearSmall()
    {
        if (std::abs(s1) < 1e-25) s1 = 0.0;
        if (std::abs(s2) < 1e-25) s2 = 0.0;
    }
};

inline double hardClip(double sample, double limit)
{
    return std::clamp(sample, -limit, limit);
}

// Width is the half-span of the quadratic transition as a fraction of the limit.
inline double kneeClip(double sample, double limit, double width)
{
    if (width <= 0.0) return hardClip(sample, limit);
    const double magnitude = std::abs(sample);
    const double radius = width * limit;
    const double start = limit - radius;
    if (magnitude <= start) return sample;
    if (magnitude >= limit + radius) return std::copysign(limit, sample);
    const double excess = magnitude - start;
    return std::copysign(start + excess * (1.0 - excess / (4.0 * radius)), sample);
}

// Host order preserves the released Soft and Hard automation endpoints.
// Editor order runs from the most gradual curve to the sharpest.
inline int clipIndex(double value) { return static_cast<int>(std::lround(3 * std::clamp(value, 0.0, 1.0))); }
inline int clipButton(int index) { return index == 3 ? 2 : 2 - index; }
inline double clipValue(int button) { return clipButton(button) / 3.0; }

inline double tanhClip(double sample, double limit)
{
    return limit * std::tanh(sample / limit);
}

inline double cubicClip(double sample, double limit)
{
    // Unit slope at zero, flat at +/-1.5 times the ceiling.
    if (std::abs(sample) >= 1.5 * limit)
        return std::copysign(limit, sample);
    const double x = sample / limit;
    return sample * (1.0 - (4.0 / 27.0) * x * x);
}

struct Settings {
    double drive = 1.0;
    std::array<Biquad, 2> pre, inverse, cuts;
    double limit = 1.0, trim = 1.0, dry = 0.0, kneeWidth = 0.25, cubic = 0.0, tanhWeight = 0.0;
    double highPass = 0.0, lowPass = 0.0;
    double biasAmount = 0.0, dcRate = 0.0;
};

inline Settings transferSettings(const Values& values)
{
    Settings settings;
    settings.biasAmount = std::clamp(values[bias], 0.0, 1.0);
    settings.limit = gain(plain(threshold, values[threshold]));
    settings.drive = gain(plain(inputGain, values[inputGain]));
    settings.trim = gain(plain(output, values[output]));
    settings.dry = plain(bypass, values[bypass]);
    // Legacy Hard automation selects the same curve with zero width.
    const auto clipMode = clipIndex(values[shape]);
    settings.tanhWeight = clipMode == 2 ? 1.0 : 0.0;
    settings.kneeWidth = clipMode == 3 ? 0.0 : values[knee];
    settings.cubic = clipMode == 1 ? 1.0 : 0.0;
    return settings;
}

inline double shapeAtLimit(double pre, const Settings& settings, double limit)
{
    const double soft = kneeClip(pre, limit, settings.kneeWidth);
    double clipped = soft;
    if (settings.cubic > 0.0)
        clipped += settings.cubic * (cubicClip(pre, limit) - soft);
    if (settings.tanhWeight > 0.0)
        clipped += settings.tanhWeight * (tanhClip(pre, limit) - soft);
    return clipped;
}

// Reduce positive headroom by up to 2/3 without changing the slope at zero.
// The negative half keeps the original ceiling. No offset is fed into silence.
inline double shapeSample(double pre, const Settings& settings)
{
    const double limit = pre > 0 && settings.biasAmount > 0
        ? settings.limit * (1.0 - (2.0 / 3.0) * settings.biasAmount) : settings.limit;
    return shapeAtLimit(pre, settings, limit);
}

struct ClipFilter {
    double biasDC = 0.0;
    std::array<FilterState, 2> preState, postState;

    double correction(double sample, const Settings& settings, double& peakReduction)
    {
        const double first = preState[0].process(sample, settings.pre[0]);
        const double pre = preState[1].process(first, settings.pre[1]);
        const double clipped = shapeSample(pre, settings);
        const double delta = clipped - pre;
        // Measure only what the clipper removes, at its internal sample rate.
        if (delta != 0.0 && settings.dry < 1.0 && std::abs(pre) > 0.0)
            peakReduction = std::max(peakReduction, (1.0 - settings.dry) * std::abs(delta / pre));
        // Track only the extra distortion caused by bias. This keeps the
        // original bass response and lets the DC estimate decay on return to zero.
        if (settings.biasAmount > 0.0 || biasDC != 0.0) {
            const double extra = pre > 0.0 && settings.biasAmount > 0.0
                ? clipped - shapeAtLimit(pre, settings, settings.limit) : 0.0;
            biasDC += settings.dcRate * (extra - biasDC);
            if (std::abs(biasDC) < 1e-25) biasDC = 0.0;
        }
        const double post = postState[1].process(delta - biasDC, settings.inverse[1]);
        return postState[0].process(post, settings.inverse[0]);
    }

    void clearSmallStates()
    {
        for (auto& filter : preState) filter.clearSmall();
        for (auto& filter : postState) filter.clearSmall();
    }
};

inline double applyCut(FilterState& state, double sample, const Biquad& filter, double amount)
{
    const double filtered = state.process(sample, filter);
    state.clearSmall();
    return sample + amount * (filtered - sample);
}

struct OutputStage {
    FilterState lowPass;

    double process(double dry, double wet, const Settings& settings)
    {
        const double output = applyCut(lowPass, wet, settings.cuts[1], settings.lowPass) * settings.trim;
        return dry + (1.0 - settings.dry) * (output - dry);
    }
};

struct NativeChannel {
    FilterState highPass;
    ClipFilter clip;
    OutputStage outputStage;

    double process(double sample, const Settings& settings, double& peakReduction)
    {
        const double filtered = applyCut(highPass, sample * settings.drive, settings.cuts[0], settings.highPass);
        const double correction = clip.correction(filtered, settings, peakReduction);
        clip.clearSmallStates();
        return outputStage.process(sample, filtered + correction, settings);
    }
};

inline void updateInverse(Settings& settings)
{
    for (unsigned i = 0; i < bands.size(); ++i)
        settings.inverse[i] = settings.pre[i].inverse();
}

template<int ratio, int latency>
struct OversampledChannel {
    static constexpr int taps = latency * ratio + 1;
    std::array<double, (taps + ratio - 1) / ratio> input {};
    std::array<double, taps * 2> residual {};
    struct DelayedSample { double dry, filtered; };
    std::array<DelayedSample, latency> delay {};
    int residualHead = 0, delayHead = 0;
    FilterState highPass;
    ClipFilter clip;
    OutputStage outputStage;

    double process(double sample, const Settings& settings, const std::array<double, taps>& fir,
                   double& peakReduction)
    {
        const double filtered = applyCut(highPass, sample * settings.drive, settings.cuts[0], settings.highPass);
        const auto delayed = delay[delayHead];
        delay[delayHead] = {sample, filtered};
        delayHead = (delayHead + 1) % latency;
        std::copy_backward(input.begin(), input.end() - 1, input.end());
        input[0] = filtered;

        double correction = 0.0;
        for (int phase = 0; phase < ratio; ++phase) {
            double upsampled = 0.0;
            for (int tap = phase; tap < taps; tap += ratio)
                upsampled += input[tap / ratio] * fir[tap];
            upsampled *= ratio;

            const double post = clip.correction(upsampled, settings, peakReduction);

            residualHead = (residualHead + taps - 1) % taps;
            residual[residualHead] = residual[residualHead + taps] = post;
            if (phase == 0) {
                for (int tap = 0; tap < taps; ++tap)
                    correction += residual[residualHead + tap] * fir[tap];
            }
        }

        clip.clearSmallStates();
        return outputStage.process(delayed.dry, delayed.filtered + correction, settings);
    }
};

template<int ratio, size_t taps>
void designFir(std::array<double, taps>& fir)
{
    constexpr double cutoff = 0.45 / ratio;
    const int last = static_cast<int>(taps) - 1;
    double sum = 0.0;
    for (int i = 0; i <= last; ++i) {
        const int x = i - last / 2;
        const double sinc = x == 0 ? 2.0 * cutoff : std::sin(2.0 * pi * cutoff * x) / (pi * x);
        const double angle = 2.0 * pi * i / last;
        const double window = 0.42 - 0.5 * std::cos(angle) + 0.08 * std::cos(2.0 * angle);
        fir[i] = sinc * window;
        sum += fir[i];
    }
    for (auto& value : fir)
        value /= sum;
}

class Engine {
public:
    void prepare(double newRate)
    {
        rate = newRate;
        smoothing = 1.0 - std::exp(-1.0 / (0.006 * rate));
        designFir<2>(fir2);
        designFir<4>(fir4);
    }

    void reset(const Values& values)
    {
        mode = effectiveMode(values);
        latency = reportedLatency(values);
        padding = latency - latencyFor(mode);
        outputDelay = {};
        delayHead = {};
        const int ratio = mode == Oversampling::x4 ? 4 : mode == Oversampling::x2 ? 2 : 1;
        dcRate = -std::expm1(-2.0 * pi * 5.0 / (rate * ratio));
        switch (mode) {
            case Oversampling::off: native = {}; break;
            case Oversampling::x2:  channels2 = {}; break;
            case Oversampling::x4:  channels4 = {}; break;
        }
        cachedValues = values;
        current = targetSettings = settingsFor(values);
        smoothingPending = false;
        peakReduction = 0.0;
    }

    Oversampling oversamplingMode() const { return mode; }
    bool needsReset(const Values& values) const
    {
        return mode != effectiveMode(values) || latency != reportedLatency(values);
    }

    Settings settingsFor(const Values& values) const
    {
        Settings settings = transferSettings(values);
        settings.dcRate = dcRate;
        settings.pre = emphasisFilters(rate, mode, values).sections;
        updateInverse(settings);
        settings.cuts = cutFilters(rate, values);
        settings.highPass = cutEnabled(hpFreq, values[hpFreq]);
        settings.lowPass = cutEnabled(lpFreq, values[lpFreq]);
        return settings;
    }

    // Block boundaries and automation points may repeat identical values.
    // Preserve the existing per-sample smoother while settings are moving.
    void updateTarget(const Values& values)
    {
        if (cachedValues == values) return;
        cachedValues = values;
        targetSettings = settingsFor(values);
        smoothingPending = true;
    }

    void advanceTarget()
    {
        if (smoothingPending)
            smoothingPending = advance(targetSettings);
    }

    bool advance(const Settings& target)
    {
        bool pending = false;
        for (unsigned i = 0; i < bands.size(); ++i) {
            pending |= approach(current.pre[i], target.pre[i]);
            pending |= approach(current.cuts[i], target.cuts[i]);
        }
        updateInverse(current);
        pending |= approach(current.limit, target.limit);
        pending |= approach(current.drive, target.drive);
        pending |= approach(current.trim, target.trim);
        pending |= approach(current.dry, target.dry);
        pending |= approach(current.biasAmount, target.biasAmount);
        pending |= approach(current.kneeWidth, target.kneeWidth);
        pending |= approach(current.cubic, target.cubic);
        pending |= approach(current.tanhWeight, target.tanhWeight);
        pending |= approach(current.highPass, target.highPass);
        pending |= approach(current.lowPass, target.lowPass);
        return pending;
    }

    double process(int channel, double input)
    {
        double output;
        switch (mode) {
            case Oversampling::x2: output = channels2[channel].process(input, current, fir2, peakReduction); break;
            case Oversampling::x4: output = channels4[channel].process(input, current, fir4, peakReduction); break;
            default: output = native[channel].process(input, current, peakReduction); break;
        }
        if (padding == 0)
            return output;
        // Pad the entire processed signal (including bypass) to the normal
        // mode's fixed latency; tracking never touches the delay line.
        auto& head = delayHead[channel];
        auto& slot = outputDelay[channel][head];
        const double delayed = slot;
        slot = output;
        head = (head + 1) % padding;
        return delayed;
    }

    double meteredInput(double sample) const
    {
        return sample * (current.drive + current.dry * (1.0 - current.drive));
    }

    double takePeakReduction()
    {
        const double peak = peakReduction;
        peakReduction = 0.0;
        return peak;
    }

private:
    bool approach(double& value, double target)
    {
        const double difference = target - value;
        if (std::abs(difference) < 1e-8) {
            value = target;
            return false;
        }
        value += smoothing * difference;
        return true;
    }
    bool approach(Biquad& value, const Biquad& target)
    {
        const Biquad difference {target.b0 - value.b0, target.b1 - value.b1, target.b2 - value.b2,
                                 target.a1 - value.a1, target.a2 - value.a2};
        // Move the section as a whole. Snapping one pole or zero coefficient
        // early can destabilize a very low-frequency filter near DC.
        if (std::max({std::abs(difference.b0), std::abs(difference.b1), std::abs(difference.b2),
                      std::abs(difference.a1), std::abs(difference.a2)}) < 1e-10) {
            value = target;
            return false;
        }
        value.b0 += smoothing * difference.b0;
        value.b1 += smoothing * difference.b1;
        value.b2 += smoothing * difference.b2;
        value.a1 += smoothing * difference.a1;
        value.a2 += smoothing * difference.a2;
        return true;
    }
    double dcRate = 0.0;
    double rate = 48000.0, smoothing = 0.0, peakReduction = 0.0;
    Settings current, targetSettings;
    Values cachedValues {};
    bool smoothingPending = false;
    Oversampling mode = Oversampling::x4;
    unsigned latency = normalLatency, padding = 0;
    std::array<std::array<double, normalLatency>, 2> outputDelay {};
    std::array<unsigned, 2> delayHead {};
    using Channel2 = OversampledChannel<2, 20>;
    using Channel4 = OversampledChannel<4, 40>;
    std::array<NativeChannel, 2> native;
    std::array<Channel2, 2> channels2;
    std::array<Channel4, 2> channels4;
    std::array<double, Channel2::taps> fir2 {};
    std::array<double, Channel4::taps> fir4 {};
};

} // namespace peakshifter
