#import <Foundation/Foundation.h>
#include <AudioToolbox/AudioToolbox.h>
#include <dlfcn.h>
#include <cmath>
#include <cstdio>
#include <initializer_list>

#define CHECK(expr) do { OSStatus s = (expr); if (s) { fprintf(stderr, "%s failed (%d)\n", #expr, int(s)); return 1; } } while (0)

static OSStatus input(void*, AudioUnitRenderActionFlags*, const AudioTimeStamp*,
                      UInt32, UInt32 frames, AudioBufferList* data)
{
    for (UInt32 c = 0; c < data->mNumberBuffers; ++c) {
        auto* samples = static_cast<float*>(data->mBuffers[c].mData);
        if (!samples) return kAudio_ParamError;
        for (UInt32 i = 0; i < frames; ++i)
            samples[i] = 2.f * std::sin(0.1f * i);
    }
    return noErr;
}

int main(int argc, char** argv)
{
    @autoreleasepool {
        if (argc != 2) return 1;
        auto* handle = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
        if (!handle) { fprintf(stderr, "%s\n", dlerror()); return 1; }
        auto factory = reinterpret_cast<AudioComponentFactoryFunction>(dlsym(handle, "AUWrapperFactory"));
        if (!factory) { fprintf(stderr, "%s\n", dlerror()); return 1; }
        AudioComponentDescription desc {'aufx', 'PkSf', 'Dnds', 0, 0};
        auto component = AudioComponentRegister(&desc, CFSTR("DundasDSP: PeakShifter"), 1280, factory);
        if (!component) return 1;
        for (UInt32 channels = 1; channels <= 2; ++channels) {
            AudioUnit unit = nullptr;
            CHECK(AudioComponentInstanceNew(component, &unit));
            AudioStreamBasicDescription format {48000, kAudioFormatLinearPCM,
                kAudioFormatFlagsNativeFloatPacked | kAudioFormatFlagIsNonInterleaved,
                4, 1, 4, channels, 32, 0};
            for (auto scope : {kAudioUnitScope_Input, kAudioUnitScope_Output})
                CHECK(AudioUnitSetProperty(unit, kAudioUnitProperty_StreamFormat, scope, 0, &format, sizeof(format)));
            AURenderCallbackStruct callback {input, nullptr};
            CHECK(AudioUnitSetProperty(unit, kAudioUnitProperty_SetRenderCallback,
                  kAudioUnitScope_Input, 0, &callback, sizeof(callback)));
            CHECK(AudioUnitInitialize(unit));
            constexpr UInt32 frames = 512;
            float samples[2][frames] {};
            struct { UInt32 count; AudioBuffer buffers[2]; } output {channels, {}};
            for (UInt32 c = 0; c < channels; ++c)
                output.buffers[c] = {1, sizeof(samples[c]), samples[c]};
            AudioTimeStamp time {};
            time.mFlags = kAudioTimeStampSampleTimeValid;
            AudioUnitRenderActionFlags flags = 0;
            CHECK(AudioUnitRender(unit, &flags, &time, 0, frames, reinterpret_cast<AudioBufferList*>(&output)));
            for (UInt32 c = 0; c < channels; ++c) {
                float peak = 0;
                for (float value : samples[c]) {
                    if (!std::isfinite(value)) return 1;
                    peak = std::fmax(peak, std::fabs(value));
                }
                printf("%u channels, channel %u peak %f\n", channels, c, peak);
                if (peak < 0.1f || peak > 1.2f) return 1;
            }
            CHECK(AudioUnitUninitialize(unit));
            CHECK(AudioComponentInstanceDispose(unit));
        }
    }
}
