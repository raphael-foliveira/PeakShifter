#pragma once

#include "Dsp.h"

namespace peakshifter {

// Static amplitude response. Frequency-dependent stages have no single
// input/output curve, so this view only includes gain, shaping and trim.
struct TransferGraph {
    static constexpr int height = 156;
    static constexpr int minimum = -39, maximum = 3, step = 6;
    static constexpr int left = 58, top = 273, width = 504, depth = 105;
    static constexpr int bottom = top + depth, right = left + width;
    static constexpr double x(double db) { return left + (db - minimum) * width / (maximum - minimum); }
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
        return y(outputDb(db)); // Clip the path at the viewport, never flatten it.
    }

    struct Marker { double px, py; bool visible, outside; };

    Marker marker(double meteredDb) const
    {
        // IN is measured after gain. The graph starts before gain.
        const double inputDb = meteredDb - (settings.dry > 0.5 ? 0.0 : 20 * std::log10(settings.drive));
        const double result = outputDb(inputDb);
        const bool visible = meteredDb > -60 && inputDb >= minimum && result >= minimum;
        return {x(std::min(inputDb, double(maximum))), y(std::min(result, double(maximum))),
                visible, inputDb > maximum || result > maximum};
    }

    Settings settings;
};
}
