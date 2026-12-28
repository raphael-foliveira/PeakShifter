#pragma once

#include "Dsp.h"

namespace peakshifter {

// Static amplitude response. Frequency-dependent stages have no single
// input/output curve, so this view only includes gain, shaping and trim.
struct TransferGraph {
    static constexpr int height = 156;
    static constexpr int minimum = -60, maximum = 24, step = 12;
    static constexpr int left = 58, top = 273, width = 504, depth = 105;
    static constexpr int bottom = top + depth, right = left + width;
    static constexpr int x(int db) { return left + (db - minimum) * width / (maximum - minimum); }
    static constexpr double y(double db)
    {
        return bottom - (db - minimum) * depth / (maximum - minimum);
    }

    explicit TransferGraph(const Values& values) : settings(transferSettings(values)) {}

    double outputDb(double inputDb) const
    {
        if (settings.dry > 0.5) return inputDb;
        const double sample = gain(inputDb) * settings.drive;
        return 20 * std::log10(shapeSample(sample, settings) * settings.trim);
    }

    double pixelY(int column) const
    {
        const double db = minimum + column * double(maximum - minimum) / width;
        return y(std::clamp(outputDb(db), double(minimum), double(maximum)));
    }

    Settings settings;
};
}
