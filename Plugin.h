#pragma once

#include "public.sdk/source/vst/vstaudioeffect.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include <atomic>
#include <cmath>
#include <algorithm>

namespace peakshifter {

struct MeterReading {
    double reduction, input, output;
    double in[2], out[2];
    bool mono;
};

// One peak per channel between UI polls. No messages or allocations in process().
struct MeterBank {
    std::atomic<float> input[2] {{0}, {0}}, output[2] {{0}, {0}};
    std::atomic<bool> mono {false};
    MeterReading take(double reduction)
    {
        MeterReading result {};
        result.reduction = reduction;
        result.mono = mono.load(std::memory_order_relaxed);
        for (int ch = 0; ch < 2; ++ch) {
            result.in[ch] = input[ch].exchange(0, std::memory_order_relaxed);
            result.out[ch] = output[ch].exchange(0, std::memory_order_relaxed);
        }
        result.input = std::max(result.in[0], result.mono ? 0.0 : result.in[1]);
        result.output = std::max(result.out[0], result.mono ? 0.0 : result.out[1]);
        return result;
    }
};

// Sample peak in dBFS. Fast attack, 30 dB/s fall, separate held readout.
struct PeakDisplay {
    double level = -60, held = -60, until = 0, last = 0;
    bool update(double peak, double now)
    {
        const double db = 20 * std::log10(std::max(0.001, peak));
        const double previous = level, oldHeld = held;
        level = std::max(db, level - 30 * std::max(0.0, now - last));
        last = now;
        if (db >= held || now >= until) {
            held = db;
            until = now + 0.8;
        }
        return previous != level || oldHeld != held;
    }
    double fraction() const { return std::clamp((level + 60) / 66, 0.0, 1.0); }
};

class Controller final : public Steinberg::Vst::EditController {
public:
    static Steinberg::FUnknown* create(void*) { return static_cast<Steinberg::Vst::IEditController*>(new Controller); }
    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override;
    Steinberg::tresult PLUGIN_API setComponentState(Steinberg::IBStream* state) override;
    Steinberg::tresult PLUGIN_API setParamNormalized(Steinberg::Vst::ParamID id,
                                                   Steinberg::Vst::ParamValue value) override;
    Steinberg::IPlugView* PLUGIN_API createView(Steinberg::FIDString type) override;
    Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage* message) override;
    double curveSampleRate() const { return sampleRate.load(std::memory_order_relaxed); }
    MeterReading pollMeters();

private:
    std::atomic<double> sampleRate {48000.0};
    std::atomic<float> clipReduction {0.0f};
    MeterBank meters;
};

} // namespace peakshifter
