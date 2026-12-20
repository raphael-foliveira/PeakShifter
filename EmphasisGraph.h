#pragma once

#include "Dsp.h"

namespace peakshifter {
constexpr int plotRangeDb = 30;
constexpr int plotStepDb = 6;

// A shelf handle sits at half of the shelf's full gain at its turnover.
constexpr double graphGainScale(bool bell)
{
    return (plotRangeDb / bandGainLimitDb) * (bell ? 1.0 : 2.0);
}
}
