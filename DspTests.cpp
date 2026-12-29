#include "Dsp.h"
#include "TransferGraph.h"
#include <cstdlib>
#include <iostream>

using namespace peakshifter;

static void require(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

static double fundamental(double hz, double amplitude, double boost)
{
    constexpr double rate = 48000;
    constexpr int count = 4800;
    auto settings = defaults;
    settings[emphasisOn] = 1.0;
    settings[bGain] = normalized(bGain, boost);
    settings[bFreq] = normalized(bFreq, 3500);
    settings[threshold] = normalized(threshold, -8);
    Engine engine;
    engine.prepare(rate);
    engine.reset(settings);
    double sine = 0, cosine = 0;
    for (int i = 0; i < count + 2400; ++i) {
        const double angle = 2 * pi * hz * i / rate;
        const double out = engine.process(0, amplitude * std::sin(angle));
        if (i >= 2400) {
            sine += out * std::sin(angle);
            cosine += out * std::cos(angle);
        }
    }
    return 2 * std::hypot(sine, cosine) / count;
}

static double filteredTone(Values values, double hz, double amplitude = 0.01)
{
    constexpr double rate = 48000;
    Engine engine;
    engine.prepare(rate);
    engine.reset(values);
    double sine = 0.0, cosine = 0.0;
    for (int i = 0; i < 24000; ++i) {
        const double angle = 2.0 * pi * hz * i / rate;
        const double out = engine.process(0, amplitude * std::sin(angle));
        require(std::isfinite(out), "The filter output is finite");
        if (i >= 12000) {
            sine += out * std::sin(angle);
            cosine += out * std::cos(angle);
        }
    }
    return 2.0 * std::hypot(sine, cosine) / (12000 * amplitude);
}

static void testSettledSmoothing()
{
    // Compare the cached-target path used in Processor::render with the
    // original always-advance path, including overlapping automation ramps,
    // repeated targets, long enough holds to settle, and fresh resets.
    for (double rate : {44100.0, 48000.0, 96000.0, 192000.0}) {
        for (double os : {0.0, 0.5, 1.0}) {
            auto v = defaults;
            v[oversampling] = os;
            Engine reference, cached;
            reference.prepare(rate);
            cached.prepare(rate);
            reference.reset(v);
            cached.reset(v);
            auto referenceTarget = reference.settingsFor(v);
            const int count = int(rate * 0.5);
            for (int i = 0; i < count; ++i) {
                if (i == 7 || i == 31 || i == count / 2) {
                    v[shape] = i == 31 ? 1.0 / 3.0 : 2.0 / 3.0;
                    v[bias] = i == 31 ? 0.0 : 0.5;
                    v[inputGain] = i == 31 ? 0.25 : 0.75;
                    v[emphasisOn] = i == 31 ? 0.0 : 1.0;
                    v[aGain] = i == 31 ? 0.2 : 0.8;
                    v[bGain] = i == 31 ? 0.7 : 0.3;
                    v[bQ] = i == 31 ? 0.4 : 0.65;
                    v[bFreq] = i == 31 ? 0.6 : 0.85;
                    v[hpFreq] = i == 31 ? 0.0 : 0.8;
                    v[lpFreq] = i == 31 ? 1.0 : 0.5;
                    v[output] = i == 31 ? 0.75 : 0.25;
                    v[threshold] = i == 31 ? 0.8 : 0.5;
                    v[bypass] = i == count / 2 ? 1.0 : 0.0;
                    v[knee] = i == 31 ? 1.0 : 0.0;
                    referenceTarget = reference.settingsFor(v);
                    cached.updateTarget(v);
                }
                if (i % 128 == 0) cached.updateTarget(v);
                reference.advance(referenceTarget);
                cached.advanceTarget();
                for (int ch = 0; ch < 2; ++ch) {
                    const double input = 0.7 * std::sin(2.0 * pi * (ch ? 997 : 113) * i / rate);
                    require(reference.meteredInput(input) == cached.meteredInput(input), "Cached smoothing input meter matches");
                    require(reference.process(ch, input) == cached.process(ch, input), "Cached smoothing matches per-sample reference exactly");
                }
                if (i % 128 == 0)
                    require(reference.takePeakReduction() == cached.takePeakReduction(), "Cached reduction meter matches");
            }
            v = defaults;
            v[oversampling] = os;
            reference.reset(v);
            cached.reset(v);
            cached.updateTarget(v);
            referenceTarget = reference.settingsFor(v);
            for (int i = 0; i < 256; ++i) {
                reference.advance(referenceTarget);
                cached.advanceTarget();
                const double input = i % 2 ? 1.0 : -1.0;
                require(reference.process(0, input) == cached.process(0, input), "Reset invalidates the previous target");
            }
        }
    }
}

static void checkFilterOrder()
{
    constexpr double rate = 48000.0;
    auto values = defaults;
    values[emphasisOn] = 1.0;
    values[shape] = 1.0;
    values[threshold] = normalized(threshold, -12);
    values[hpFreq] = normalized(hpFreq, 150);
    values[lpFreq] = normalized(lpFreq, 4000);
    values[bGain] = normalized(bGain, 9);
    const auto cuts = cutFilters(rate, values);
    for (const double mode : {0.0, 0.5, 1.0}) {
        values[oversampling] = mode;
        auto clipOnly = values;
        clipOnly[hpFreq] = defaults[hpFreq];
        clipOnly[lpFreq] = defaults[lpFreq];
        auto bypassed = values;
        bypassed[bypass] = 1.0;
        Engine actual, clip, dry;
        for (auto* engine : {&actual, &clip, &dry}) engine->prepare(rate);
        actual.reset(values);
        clip.reset(clipOnly);
        dry.reset(bypassed);
        FilterState inputCut, outputCut;
        std::array<double, 8192> input {};
        const auto latency = reportedLatency(values);
        for (unsigned i = 0; i < input.size(); ++i) {
            input[i] = 0.6 * std::sin(2 * pi * 80 * i / rate) + 0.34 * std::sin(2 * pi * 7000 * i / rate);
            const double emphInput = inputCut.process(input[i], cuts[0]);
            const double expected = outputCut.process(clip.process(0, emphInput), cuts[1]);
            require(std::abs(actual.process(0, input[i]) - expected) < 1e-10,
                    "HP feeds the clipper and LP filters its output in each oversampling mode");
            require(dry.process(0, input[i]) == (i < latency ? 0.0 : input[i - latency]),
                    "Bypass remains an unfiltered, latency-aligned copy");
        }
    }
}

static void checkClipMeter()
{
    Engine engine;
    engine.prepare(48000);
    for (const double mode : {0.0, 0.5, 1.0}) {
        auto values = defaults;
        values[oversampling] = mode;
        values[shape] = 1.0;
        values[threshold] = normalized(threshold, -6);
        values[output] = 1.0;
        values[lpFreq] = 0.0;
        engine.reset(values);
        for (int i = 0; i < 256; ++i)
            engine.process(0, 0.1);
        require(engine.takePeakReduction() == 0.0, "Output filtering and gain do not register as clipping");
        for (int i = 0; i < 256; ++i)
            engine.process(1, 1.0);
        require(engine.takePeakReduction() > 0.0, "The onset of a clipped signal registers on the meter");
        for (int i = 0; i < 128; ++i)
            engine.process(1, 1.0);
        const double peak = engine.takePeakReduction();
        const double db = -20.0 * std::log10(1.0 - peak);
        require(std::abs(db - 6.0) < 0.02, "Meter follows the steady-state internal level on the right channel");
        require(engine.takePeakReduction() == 0.0, "Reading the meter clears the previous block peak");
        values[bypass] = 1.0;
        engine.reset(values);
        for (int i = 0; i < 256; ++i)
            engine.process(1, 1.0);
        require(engine.takePeakReduction() == 0.0, "Bypass idles the clip meter");
    }
}

static void checkShelves()
{
    for (unsigned i = 0; i < bands.size(); ++i) {
        const auto ids = bands[i];
        require(std::abs(plain(ids.q, defaults[ids.q]) - std::sqrt(0.5)) < 1e-12,
                "Shelves start at Butterworth Q");
        for (auto mode : {Oversampling::off, Oversampling::x2, Oversampling::x4})
        for (double db : {-24.0, 24.0})
        for (double q : {0.25, std::sqrt(0.5), 8.0}) {
            auto values = defaults;
            values[emphasisOn] = 1.0;
            values[ids.gain] = normalized(ids.gain, db);
            values[ids.frequency] = normalized(ids.frequency, 1000);
            values[ids.q] = normalized(ids.q, q);
            const auto filters = emphasisFilters(48000, mode, values);
            const auto s = filters.sections[i];
            const double rate = filters.rate;
            require(std::abs(responseDb(s, rate, 1000) - db / 2) < 1e-8,
                    "Shelf handle stays at half gain for every Q");
            require(std::abs(responseDb(s, rate, i == 0 ? 0 : rate / 2) - db) < 1e-8,
                    "Shelf reaches its specified gain at the correct end");
            const double shoulder = responseDb(s, rate, i == 0 ? 500 : 2000) / db;
            require(q > 1 ? shoulder > 1 : shoulder < 1 && shoulder > 0.5,
                    "High Q adds shelf overshoot while lower Q stays smooth");
            for (double hz : {20.0, 500.0, 1000.0, 2000.0, 20000.0})
                require(std::abs(responseDb(s, rate, hz) + responseDb(s.inverse(), rate, hz)) < 1e-8,
                        "Resonant shelf and inverse cancel");
        }
    }
}

static void testBiasTail()
{
    constexpr int rate = 48000;
    for (double os : {0.0, 0.5, 1.0}) {
        for (bool turnBiasOff : {false, true}) {
            auto v = defaults;
            v[oversampling] = os;
            v[shape] = 1.0; // Hard clip.
            v[bias] = 1.0;
            Engine e;
            e.prepare(rate);
            e.reset(v);
            // Include any host compensation padding, not just the FIR delay.
            int latency = 0;
            while (latency < 128 && e.process(0, latency == 0 ? 0.01 : 0.0) == 0.0)
                ++latency;
            require(latency < 128, "Find the delayed impulse before measuring decay");
            e.reset(v);
            for (int i = 0; i < rate; ++i)
                e.process(0, 2.0 * std::sin(2.0 * pi * 997.0 * i / rate));

            // A host might query with Bias already off, but the DSP still has
            // a nonzero estimate from the preceding audio.
            if (turnBiasOff) v[bias] = 0.0;
            const auto target = e.settingsFor(v);
            const int oldTail = latency + rate / 20;
            const int tail = latency + int(std::ceil(rate * tailSeconds(v)));
            require(tail >= rate + latency, "Reserve bias decay even after Bias is switched off");
            for (int i = 1; i <= tail + 1; ++i) {
                e.advance(target);
                const double out = e.process(0, 0.0);
                if (i == oldTail)
                    require(std::abs(out) > 0.01, "Bias can still be audible at the old advertised tail");
                if (i >= tail)
                    require(std::abs(out) < 1e-7, "Bias decays below -140 dBFS within advertised tail");
            }
        }
    }
    auto v = defaults;
    v[emphasisOn] = 1.0;
    require(tailSeconds(v) == 4.0, "Retain conservative resonant-emphasis tail");
}

static void testBias()
{
    require(bias == 24 && defaults[bias] == 0 && plain(bias, 0.5) == 50, "Bias is appended and defaults off");
    for (double mode : {0.0, 1.0/3, 2.0/3, 1.0}) {
        auto v = defaults;
        v[shape] = mode;
        v[threshold] = 1;
        const TransferGraph original(v);
        v[bias] = 0.75;
        const TransferGraph asymmetric(v);
        require(!original.split() && asymmetric.split(), "Show both transfer curves only with bias");
        require(asymmetric.outputDb(0) < asymmetric.outputDb(0, true) &&
                asymmetric.outputDb(0, true) == original.outputDb(0), "Negative half retains original threshold");
        for (double amount : {0.0, 0.25, 0.75, 1.0}) {
            v[bias] = amount;
            auto settings = transferSettings(v);
            require(shapeSample(0, settings) == 0, "Bias maps silence to silence");
            double last = -1;
            for (int i = -2000; i <= 2000; ++i) {
                const double x = i / 500.0;
                const double y = shapeSample(x, settings);
                require(y >= last - 1e-14 && std::abs(y) <= 1.0 + 1e-14, "Biased transfer bounded and monotonic");
                if (amount == 0 || x < 0)
                    require(y == shapeAtLimit(x, settings, 1), "Original symmetric processing");
                last = y;
            }
        }
        for (double os : {0.0, 0.5, 1.0}) {
            v[oversampling] = os;
            for (double amount : {0.0, 0.75}) {
                v[bias] = amount;
                Engine engine;
                engine.prepare(48000);
                engine.reset(v);
                constexpr int samples = 48000;
                double dc = 0, real = 0, imaginary = 0;
                for (int i = -samples; i < samples; ++i) {
                    const double phase = 2 * pi * 500 * i / samples;
                    const double out = engine.process(0, 0.95 * std::sin(phase));
                    require(engine.process(1, 0) == 0, "Independent DC estimates");
                    if (i >= 0) {
                        dc += out;
                        real += out * std::cos(2 * phase);
                        imaginary += out * std::sin(2 * phase);
                    }
                }
                const double h2 = 2 * std::hypot(real, imaginary) / samples;
                // The finite downsampling filter can fold a tiny amount of
                // high-frequency energy back to DC. Require < -160 dBFS there.
                require(std::abs(dc / samples) < (os == 0 ? 1e-12 : 1e-8), "Steady-state DC removed");
                require(amount == 0 ? h2 < 1e-10 : h2 > 0.01, "Bias produces a measurable second harmonic");
                if (amount > 0)
                    std::cout << "mode=" << clipIndex(mode) << " OS=" << (1 << int(2 * os))
                              << " H2=" << 20*std::log10(h2) << " dBFS DC=" << dc / samples << '\n';
            }
        }
    }
    for (double rate : {44100.0, 96000.0, 192000.0}) {
        auto v = defaults;
        Engine engine;
        engine.prepare(rate);
        engine.reset(v);
        v[bias] = 1;
        const auto target = engine.settingsFor(v);
        for (int i=0; i<4096; ++i) {
            engine.advance(target);
            require(std::isfinite(engine.process(0, 0.9)), "Bias automation stays finite");
        }
        v[bypass] = 1;
        engine.reset(v);
        require(!TransferGraph(v).split(), "Bypass hides the split");
        for (int i=0; i<128; ++i)
            require(engine.process(0, i == 0 ? 1 : 0) == (i == 40 ? 1 : 0), "Biased bypass remains dry");
    }
}

static void checkLatencyMode()
{
    static_assert(zeroLatency == 25, "Preserve released parameter IDs");
    for (double rate : {44100.0, 48000.0, 96000.0, 192000.0}) {
        Engine engine, nativeReference;
        engine.prepare(rate);
        nativeReference.prepare(rate);
        for (double os : {0.0, 0.5, 1.0}) {
            for (double tracking : {0.0, 1.0, 0.0}) {
                auto values = defaults;
                values[oversampling] = os;
                values[zeroLatency] = tracking;
                const unsigned delay = tracking ? 0 : 40;
                require(reportedLatency(values) == delay, "Normal is 40 samples; tracking is zero");
                for (double dry : {0.0, 1.0}) {
                    values[bypass] = dry;
                    engine.reset(values);
                    require(engine.oversamplingMode() == (tracking ? Oversampling::off : modeFor(os)),
                            "Tracking overrides but preserves selected oversampling");
                    for (unsigned i = 0; i < 256; ++i) {
                        require(engine.process(0, i == 0 ? 0.01 : 0.0) == (i == delay ? 0.01 : 0.0),
                                "Reported delay matches active and bypass impulses");
                        require(engine.process(1, 0.0) == 0.0, "Latency padding is channel independent");
                    }
                }
                if (tracking) {
                    values[bypass] = 0;
                    values[bias] = 0.7;
                    values[emphasisOn] = 1;
                    values[bGain] = normalized(bGain, 9);
                    values[hpFreq] = normalized(hpFreq, 100);
                    auto reference = values;
                    reference[oversampling] = 0;
                    engine.reset(values);
                    nativeReference.reset(reference);
                    require(!engine.needsReset(reference), "Changing saved OS while tracking does not reset DSP");
                    for (int i = 0; i < 1000; ++i) {
                        const double x = 1.2 * std::sin(2 * pi * 3000 * i / rate);
                        require(engine.process(0, x) == nativeReference.process(0, x),
                                "Tracking uses the identical native nonlinear path at every selected OS");
                    }
                }
            }
        }
    }
}

int main()
{
    checkLatencyMode();
    testBias();
    for (double mode : {0., 1./3, 2./3, 1.}) {
        for (double width : {0., 0.25, 1.}) {
            auto v = defaults;
            v[shape] = mode;
            v[knee] = width;
            v[inputGain] = normalized(inputGain, 9);
            v[threshold] = normalized(threshold, -8);
            v[output] = normalized(output, -4);
            v[oversampling] = 0;
            v[zeroLatency] = 1;
            Engine reference;
            reference.prepare(48000);
            reference.reset(v);
            const TransferGraph graph(v);
            for (int db = TransferGraph::minimum; db <= TransferGraph::maximum; ++db) {
                const double expected = 20 * std::log10(reference.process(0, gain(db)));
                require(std::abs(expected - graph.outputDb(db)) < 1e-9, "Transfer tracks native DSP");
                require(std::abs(graph.pixelY(TransferGraph::x(db) - TransferGraph::left)
                    - TransferGraph::y(expected)) < 1e-9, "Transfer pixel mapping");
            }
            const auto point = graph.marker(-3);
            require(point.visible && !point.outside && std::abs(point.px - TransferGraph::x(-12)) < 1e-9
                && std::abs(point.py - TransferGraph::y(graph.outputDb(-12))) < 1e-9,
                "Marker compensates for input gain once");
            require(!graph.marker(-60).visible && !graph.marker(-35).visible, "Quiet input hides marker");
            require(graph.marker(14).outside && graph.marker(14).px == TransferGraph::right, "Input past right edge");
            v[bypass] = 1;
            require(TransferGraph(v).marker(-3).px == TransferGraph::x(-3), "Bypass marker ignores gain");
            require(TransferGraph(v).outputDb(-4) == -4, "Bypass shows unity");
        }
    }
    {
        auto v = defaults;
        v[output] = 1;
        v[knee] = 0;
        const TransferGraph plot(v);
        require(plot.marker(0).outside && plot.marker(0).py == TransferGraph::top,
                "Output trim can push the marker above the viewport");
        require(plot.pixelY(TransferGraph::width) < TransferGraph::top, "No false ceiling at +3");
    }
    testBiasTail();
    checkShelves();
    require(plain(threshold, defaults[threshold]) == -1.0, "New threshold defaults to -1 dBFS");
    require(defaults[emphasisOn] == 0.0, "New instances start with emphasis off");
    require(plain(inputGain, defaults[inputGain]) == 0, "Input starts at unity");
    for (double os : {0.0, 0.5, 1.0}) {
        auto values = defaults;
        values[oversampling] = os;
        values[inputGain] = normalized(inputGain, 12);
        values[shape] = 1;
        Engine driven;
        driven.prepare(48000);
        for (double dry : {0.0, 1.0}) {
            values[bypass] = dry;
            driven.reset(values);
            const double factor = dry ? 1.0 : gain(12);
            require(std::abs(driven.meteredInput(0.01) - 0.01 * factor) < 1e-12, "Meter follows drive and bypass");
            for (unsigned i = 0; i <= reportedLatency(values); ++i) {
                const auto y = driven.process(0, i == 0 ? 0.01 : 0);
                const auto expected = i == reportedLatency(values) ? 0.01 * factor : 0.0;
                require(std::abs(y - expected) < 1e-12, "Input gain preserves dry bypass and latency");
            }
            for (int i = 0; i < 1000; ++i) driven.process(0, 0.3);
            require((driven.takePeakReduction() > 0) == (dry == 0), "Drive hits the clipper only when active");
        }
    }
    require(kneeClip(0.75, 1.0, defaults[knee]) == 0.75, "The linear region ends at the start of the knee");
    require(kneeClip(1.25, 1.0, defaults[knee]) == 1.0 && kneeClip(-10.0, 1.0, defaults[knee]) == -1.0, "Both clip polarities saturate");
    require(std::abs(kneeClip(1.0, 1.0, defaults[knee]) - 0.9375) < 1e-14, "The midpoint lies on the soft knee");
    require(hardClip(0.99, 1.0) == 0.99 && hardClip(-2.0, 1.0) == -1.0, "Hard clip has a sharp ceiling");
    for (double limit : {0.02, 0.5, 1.0}) {
        double last = 0;
        for (int i = 0; i <= 2000; ++i) {
            const double x = limit * (i / 1000.0);
            const double y = cubicClip(x, limit);
            require(y >= last && y <= limit && y == -cubicClip(-x, limit),
                    "Cubic stays monotonic, bounded and symmetric");
            last = y;
        }
        require(last == limit && cubicClip(1.5 * limit, limit) == limit, "Cubic reaches a flat ceiling");
        require(std::abs(cubicClip(limit, limit) / limit - 23.0 / 27.0) < 1e-12, "Cubic at threshold");
        require(std::abs(cubicClip(1e-7 * limit, limit) / (1e-7 * limit) - 1) < 1e-12, "Cubic small-signal gain");
    }
    for (double os : {0.0, 0.5, 1.0}) {
        auto values = defaults;
        values[shape] = 1.0 / 3.0;
        values[oversampling] = os;
        Engine cubic;
        cubic.prepare(48000);
        cubic.reset(values);
        const double limit = gain(plain(threshold, values[threshold]));
        for (int i = 0; i < 256; ++i) {
            const double y = cubic.process(0, limit);
            if (i > 128)
                require(std::abs(y / limit - 23.0 / 27.0) < 1e-5, "Cubic at all oversampling settings");
        }
    }
    require(knee == 22 && defaults[knee] == 0.25, "Append width without changing released IDs");
    require(clipButton(clipIndex(1.0)) == 2, "Legacy Hard displays as Knee");
    for (double width : {0.0, 1e-10, 0.25, 0.5, 1.0}) {
        auto v = defaults;
        v[knee] = width;
        Engine e;
        e.prepare(48000);
        v[oversampling] = 0;
        v[zeroLatency] = 1;
        v[threshold] = 1;
        e.reset(v);
        double last = 0;
        for (int i = 0; i <= 2000; ++i) {
            const double x = i / 1000.0;
            const double y = e.process(0, x);
            require(y >= last && y <= 1 && y <= x, "Knee is monotone and bounded");
            require(std::abs(y + e.process(1, -x)) < 1e-12, "Knee is symmetric");
            if (width == 0) require(y == hardClip(x, 1), "Zero width hard clips");
            last = y;
        }
        require(std::abs(e.process(0, 1) - (1 - width / 4)) < 1e-12, "Knee midpoint");
        v[shape] = 1;
        e.reset(v);
        require(e.process(0, 1) == 1, "Legacy Hard ignores width");
    }
    for (int button = 0; button < 3; ++button)
        require(clipButton(clipIndex(clipValue(button))) == button, "Clip buttons round trip");
    for (double limit : {0.02, 0.5, 1.0}) {
        double previous = 0;
        for (int i = 0; i <= 2000; ++i) {
            const double x = limit * i / 100.0;
            const double y = tanhClip(x, limit);
            require(y >= previous && y <= limit && y == -tanhClip(-x, limit), "Tanh symmetry and bounds");
            previous = y;
        }
        require(std::abs(tanhClip(limit * 1e-7, limit) / (limit * 1e-7) - 1) < 1e-12, "Tanh small signal");
    }
    for (double os : {0.0, 0.5, 1.0}) {
        auto values = defaults;
        values[shape] = clipValue(0);
        values[oversampling] = os;
        Engine saturator;
        saturator.prepare(48000);
        saturator.reset(values);
        const double limit = gain(plain(threshold, values[threshold]));
        for (int i = 0; i < 256; ++i) {
            const double y = saturator.process(0, limit);
            require(saturator.process(1, 0) == 0, "Tanh channel isolation");
            if (i > 128)
                require(std::abs(y / limit - 0.761594155956) < 1e-5, "Tanh at all oversampling settings");
        }
    }
    require(bandType(defaults[aType]) == BandType::lowShelf && bandType(defaults[bType]) == BandType::highShelf,
            "The two shelves face opposite ends of the spectrum by default");
    auto enabled = defaults;
    enabled[emphasisOn] = 1.0;
    const auto flat = emphasisFilters(48000, Oversampling::x4, enabled);
    for (auto filter : flat.sections)
        for (const double hz : {20.0, 250.0, 3500.0, 20000.0})
            require(std::abs(responseDb(filter, flat.rate, hz)) < 1e-10, "Each default emphasis band is flat");

    auto settings = defaults;
    settings[emphasisOn] = 1.0;
    settings[bGain] = 1.0;
    for (double rate : {44100.0, 48000.0, 96000.0, 192000.0}) {
        for (double factor : {0.0, 0.5, 1.0}) {
            settings[oversampling] = factor;
            const int latency = static_cast<int>(reportedLatency(settings));
            for (double bypassValue : {0.0, 1.0}) {
                settings[bypass] = bypassValue;
                Engine engine;
                engine.prepare(rate);
                engine.reset(settings);
                for (int i = 0; i < 256; ++i) {
                    const double amplitude = bypassValue == 0.0 ? 0.001 : 0.9;
                    const double x = i == 0 ? amplitude : 0.0;
                    const double expected = i == latency ? amplitude : 0.0;
                    require(engine.process(0, x) == expected, "Below-knee and bypass impulses match the reported delay");
                    require(engine.process(1, 0.0) == 0.0, "Channels remain independent");
                }
            }
        }
    }

    const double lowDry = fundamental(80, 0.25, 0);
    const double lowEmphasized = fundamental(80, 0.25, 12);
    const double highDry = fundamental(7000, 0.25, 0);
    const double highEmphasized = fundamental(7000, 0.25, 12);
    std::cout << "80 Hz attenuation: " << 20 * std::log10(lowEmphasized / lowDry)
              << " dB; 7 kHz attenuation: " << 20 * std::log10(highEmphasized / highDry) << " dB" << std::endl;
    require(std::abs(lowDry - lowEmphasized) < 1e-10, "The 80 Hz body remains linear at this level");
    require(highEmphasized < 0.75 * highDry, "The emphasis knocks down the 7 kHz fundamental");

    Engine engine;
    engine.prepare(48000);
    auto hardSettings = defaults;
    hardSettings[oversampling] = 0.0;
    hardSettings[zeroLatency] = 1.0;
    hardSettings[shape] = 1.0;
    engine.reset(hardSettings);
    const double ceiling = gain(plain(threshold, hardSettings[threshold]));
    require(std::abs(engine.process(0, 0.9) - ceiling) < 1e-14, "Hard clip in Off mode clamps the very first sample");
    require(std::abs(engine.process(0, -0.9) + ceiling) < 1e-14, "Hard clip clamps the opposite polarity");

    auto advanced = defaults;
    advanced[threshold] = normalized(threshold, -9);
    advanced[emphasisOn] = 1.0;
    advanced[eqMode] = 1.0;
    advanced[aType] = 2.0 / 3.0;
    advanced[aGain] = normalized(aGain, 15.0);
    advanced[aFreq] = normalized(aFreq, 7000);
    advanced[bType] = 1.0 / 3.0;
    advanced[bGain] = normalized(bGain, -12.0);
    advanced[bFreq] = normalized(bFreq, 200);
    for (const auto mode : {Oversampling::off, Oversampling::x2, Oversampling::x4}) {
        const auto filters = emphasisFilters(48000, mode, advanced);
        require(std::abs(responseDb(filters.sections[0], filters.rate, 7000) - 15.0) < 1e-10,
                "Bell reaches its gain at its center frequency");
        for (const double hz : {20.0, 200.0, 1000.0, 7000.0, 20000.0})
            for (const auto& section : filters.sections)
                require(std::abs(responseDb(section, filters.rate, hz) +
                                 responseDb(section.inverse(), filters.rate, hz)) < 1e-8,
                        "The de-emphasis is the inverse of every active section");
        advanced[oversampling] = static_cast<unsigned>(mode) * 0.5;
        engine.reset(advanced);
        const auto latency = reportedLatency(advanced);
        for (unsigned i = 0; i < 128; ++i)
            require(engine.process(0, i == 0 ? 0.001 : 0.0) == (i == latency ? 0.001 : 0.0),
                    "Two-band mode is transparent below the clip knee");
    }
    require(filteredTone(advanced, 7000, 0.25) < 0.6,
            "Boosting the bell makes an otherwise linear high tone hit the clipper");
    auto emphasisOff = advanced;
    emphasisOff[emphasisOn] = 0.0;
    require(std::abs(filteredTone(emphasisOff, 7000, 0.25) - 1.0) < 1e-10,
            "Turning emphasis off skips both EQ stages at their stored settings");
    require(std::abs(filteredTone(advanced, 80, 0.25) - 1.0) < 1e-10,
            "The low shelf can keep an equal-level bass tone below the knee");
    // Both cuts shape the linear response below the knee, and bypass skips them.
    advanced[oversampling] = 0.0;
    advanced[hpFreq] = normalized(hpFreq, 100);
    advanced[lpFreq] = normalized(lpFreq, 4000);
    require(filteredTone(advanced, 20) < 0.05 && filteredTone(advanced, 16000) < 0.05,
            "The independent cuts remove signal at both ends");
    require(filteredTone(advanced, 500) > 0.99, "The output cuts leave the midband intact");
    advanced[emphasisOn] = 0.0;
    require(filteredTone(advanced, 20) < 0.05 && filteredTone(advanced, 16000) < 0.05,
            "Both cut filters stay active with emphasis off");
    advanced[bypass] = 1.0;
    require(std::abs(filteredTone(advanced, 20) - 1.0) < 1e-10, "Bypass skips the output cuts");
    testSettledSmoothing();
    checkFilterOrder();
    checkClipMeter();

    auto sweep = defaults;
    sweep[eqMode] = 1.0;
    sweep[aType] = 2.0 / 3.0;
    sweep[aFreq] = normalized(aFreq, 20);
    sweep[aQ] = 1.0;
    sweep[aGain] = 1.0;
    engine.prepare(192000);
    engine.reset(sweep);
    auto target = engine.settingsFor(sweep);
    for (int i = 0; i < 60000; ++i) {
        if (i % 1000 == 0) {
            sweep[aGain] = i % 2000 ? 0.0 : 1.0;
            sweep[hpFreq] = i % 2000 ? 0.0 : 1.0;
            sweep[emphasisOn] = i % 4000 ? 1.0 : 0.0;
            target = engine.settingsFor(sweep);
        }
        engine.advance(target);
        const double out = engine.process(0, 0.22 * std::sin(2 * pi * 20.0 * i / 192000.0));
        require(std::isfinite(out) && std::abs(out) < 16.0, "Extreme low-frequency automation remains bounded");
    }
    engine.prepare(48000);
    engine.reset(defaults);
    auto targetValues = defaults;
    targetValues[emphasisOn] = 1.0;
    targetValues[bGain] = 1.0;
    targetValues[threshold] = 0.0;
    targetValues[output] = 1.0;
    target = engine.settingsFor(targetValues);
    for (int i = 0; i < 18000; ++i) {
        engine.advance(target);
        const double out = engine.process(0, 0.01);
        require(std::isfinite(out), "Smoothed parameter changes produce finite output");
        if (i == 17999)
            require(std::abs(out - 0.01 * gain(12)) < 1e-10, "Output trim reaches its target");
    }
}
