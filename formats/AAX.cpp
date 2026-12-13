#include "../Dsp.h"
#include "public.sdk/source/vst/aaxwrapper/aaxwrapper_description.h"
#include "pluginterfaces/base/futils.h"
#include <cstring>

namespace peakshifter { extern const Steinberg::FUID processorId; }

int* forceLinkAAXWrapper = &AAXWrapper_linkAnchor;

AAX_Effect_Desc* AAXWrapper_GetDescription()
{
    using namespace peakshifter;
    static const auto latency = latencyFor(modeFor(defaults[oversampling]));
    static AAX_Plugin_Desc layouts[] = {
        {"com.dundasdsp.peakshifter.mono", "PeakShifter", CCONST('P','k','N','1'),
         CCONST('P','k','A','1'), 1, 1, 0, nullptr, nullptr, nullptr, latency},
        {"com.dundasdsp.peakshifter.stereo", "PeakShifter", CCONST('P','k','N','2'),
         CCONST('P','k','A','2'), 2, 2, 0, nullptr, nullptr, nullptr, latency},
        {}
    };
    static AAX_Effect_Desc effect = [] {
        AAX_Effect_Desc desc = {"DundasDSP", "PeakShifter", CCONST('D','n','d','s'),
            CCONST('P','k','S','f'), "Fx|Distortion", {}, PEAKSHIFTER_VERSION, nullptr, layouts};
        std::memcpy(desc.mVST3PluginID, static_cast<const char*>(processorId), sizeof(desc.mVST3PluginID));
        return desc;
    }();
    return &effect;
}
