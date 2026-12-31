#include "Dsp.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "public.sdk/source/common/memorystream.h"
#include "base/source/fstreamer.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace peakshifter;

static void check(bool ok, const char* description)
{
    if (!ok) {
        std::fprintf(stderr, "Failed: %s (Win32 error %lu)\n", description, GetLastError());
        std::exit(1);
    }
}

struct Frame : IPlugFrame {
    tresult PLUGIN_API queryInterface(const TUID, void** object) override
    {
        *object = nullptr;
        return kNoInterface;
    }
    uint32 PLUGIN_API addRef() override { return 1; }
    uint32 PLUGIN_API release() override { return 1; }
    tresult PLUGIN_API resizeView(IPlugView* view, ViewRect* size) override { return view->onSize(size); }
};

struct Handler : IComponentHandler {
    IAudioProcessor* processor = nullptr;
    ParameterChanges pending{parameterCount};
    uint32 latency = 0;
    int changes = 0;
    tresult PLUGIN_API queryInterface(const TUID, void** object) override
    {
        *object = nullptr;
        return kNoInterface;
    }
    uint32 PLUGIN_API addRef() override { return 1; }
    uint32 PLUGIN_API release() override { return 1; }
    tresult PLUGIN_API beginEdit(ParamID) override { return kResultOk; }
    tresult PLUGIN_API endEdit(ParamID) override { return kResultOk; }
    tresult PLUGIN_API performEdit(ParamID id, ParamValue value) override
    {
        int32 queueIndex, pointIndex;
        return pending.addParameterData(id, queueIndex)->addPoint(0, value, pointIndex);
    }
    tresult PLUGIN_API restartComponent(int32 flags) override
    {
        if (flags & kLatencyChanged) {
            ++changes;
            latency = processor->getLatencySamples();
        }
        return kResultOk;
    }
};

static void processImpulse(IAudioProcessor* processor, Handler& handler, unsigned delay, float pulse = 0.01f,
                           int channels = 2)
{
    float impulse[128]{pulse}, silent[128]{}, left[128]{}, right[128]{};
    float* inputs[]{impulse, silent};
    float* outputs[]{left, right};
    AudioBusBuffers in{}, out{};
    in.numChannels = out.numChannels = channels;
    in.channelBuffers32 = inputs;
    out.channelBuffers32 = outputs;
    ProcessData data{};
    data.numInputs = data.numOutputs = 1;
    data.inputs = &in;
    data.outputs = &out;
    data.numSamples = 128;
    data.symbolicSampleSize = kSample32;
    data.inputParameterChanges = &handler.pending;
    check(processor->process(data) == kResultOk, "process audio in host");
    handler.pending.clearQueue();
    if (pulse != 0.01f)
        return;
    for (unsigned i = 0; i < 128; ++i)
        check(left[i] == (i == delay ? impulse[0] : 0.0f) && right[i] == 0.0f,
              "impulse lands exactly at the latency reported to the host");
}

int wmain(int argc, wchar_t** argv)
{
    check(argc == 2, "path to plugin binary");
    const HMODULE module = LoadLibraryW(argv[1]);
    check(module != nullptr, "load plugin module");
    const auto init = reinterpret_cast<bool (*)()>(GetProcAddress(module, "InitDll"));
    const auto exitModule = reinterpret_cast<bool (*)()>(GetProcAddress(module, "ExitDll"));
    const auto getFactory =
        reinterpret_cast<IPluginFactory*(PLUGIN_API*)()>(GetProcAddress(module, "GetPluginFactory"));
    check(init && exitModule && getFactory && init(), "load exports and initialize");
    auto* factory = getFactory();
    PClassInfo info{};
    check(factory && factory->getClassInfo(1, &info) == kResultOk, "enumerate controller");
    IEditController* controller = nullptr;
    check(factory->createInstance(info.cid, INLINE_UID_OF(IEditController),
                                  reinterpret_cast<void**>(&controller)) == kResultOk,
          "create controller");
    HostApplication host;
    IComponent* component = nullptr;
    check(factory->getClassInfo(0, &info) == kResultOk &&
              factory->createInstance(info.cid, INLINE_UID_OF(IComponent), reinterpret_cast<void**>(&component)) ==
                  kResultOk,
          "create processor component");
    check(controller->initialize(&host) == kResultOk && component->initialize(&host) == kResultOk,
          "initialize controller and processor");
    FUnknownPtr<IAudioProcessor> processor(component);
    FUnknownPtr<IConnectionPoint> processorConnection(component), editorConnection(controller);
    check(processorConnection->connect(editorConnection) == kResultOk &&
              editorConnection->connect(processorConnection) == kResultOk,
          "connect the controller and processor");
    Handler handler;
    handler.processor = processor;
    controller->setComponentHandler(&handler);
    ProcessSetup setup{kRealtime, kSample32, 128, 48000.0};
    check(processor->setupProcessing(setup) == kResultOk && component->setActive(true) == kResultOk &&
              processor->setProcessing(true) == kResultOk,
          "initialize audio processing");
    check(processor->getLatencySamples() == 40, "default 4x latency");
    check(controller->getParamNormalized(aType) == 1.0 / 3.0 && controller->getParamNormalized(bType) == 1.0 &&
              controller->getParamNormalized(aGain) == 0.5 && controller->getParamNormalized(bGain) == 0.5,
          "start with low and high shelves at zero dB");
    processImpulse(processor, handler, 40);
    check(controller->getParamNormalized(emphasisOn) == 0, "new instance defaults to broadband clipping");
    check(controller->normalizedParamToPlain(threshold, controller->getParamNormalized(threshold)) == -1.0,
          "new -1 dBFS threshold");
    auto* firstView = controller->createView(ViewType::kEditor);
    ViewRect firstBounds{};
    check(firstView && firstView->getSize(&firstBounds) == kResultOk && firstBounds.getHeight() == 432,
          "new instance opens compact");
    firstView->release();
    controller->setParamNormalized(emphasisOn, 0);
    for (int run = 0; run < 8; ++run) {
        const int eq = run & 1, curve = (run >> 1) & 1;
        const int logicalH = 432 + eq * 244 + curve * 156;
        controller->setParamNormalized(emphasisOn, eq);
        controller->setParamNormalized(showCurve, curve);
        handler.performEdit(emphasisOn, eq);
        handler.performEdit(showCurve, curve);
        auto* editor = controller->createView(ViewType::kEditor);
        check(editor != nullptr, "make editor");
        Frame frame;
        editor->setFrame(&frame);
        ViewRect size{};
        check(editor->getSize(&size) == kResultOk && size.getWidth() == 864 && size.getHeight() == logicalH,
              "query editor dimensions");
        const int scale = run / 4 + 1;
        const int imageWidth = 864 * scale, imageHeight = logicalH * scale;
        HWND parent = CreateWindowExW(0, L"STATIC", L"VST3 editor test", WS_OVERLAPPEDWINDOW, 0, 0, imageWidth + 40,
                                      imageHeight + 60, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        check(parent != nullptr, "create host window");
        check(editor->attached(parent, kPlatformTypeHWND) == kResultOk, "attach editor");
        HWND window = GetWindow(parent, GW_CHILD);
        check(window != nullptr, "find attached editor window");
        ViewRect scaledRect(0, 0, imageWidth, imageHeight);
        check(editor->onSize(&scaledRect) == kResultOk, "apply host size");
        const auto point = [scale](int x, int y) { return MAKELPARAM(x * scale, y * scale); };
        auto click = [&](int x, int y = 0) {
            if (!y)
                y = 36;
            SendMessageW(window, WM_LBUTTONDOWN, MK_LBUTTON, point(x, y));
            SendMessageW(window, WM_LBUTTONUP, 0, point(x, y));
        };
        for (int i = 0; i < 3; ++i) {
            int n = handler.changes;
            click(400 + 54 * i);
            check(handler.changes == n && controller->getParamNormalized(oversampling) == 0.5 * i,
                  "OS without PDC change");
            processImpulse(processor, handler, 40);
            click(620);
            check(handler.changes == n + 1 && handler.latency == 0 &&
                      controller->getParamNormalized(zeroLatency) == 1,
                  "tracking on");
            click(400 + 54 * ((i + 1) % 3));
            check(controller->getParamNormalized(oversampling) == 0.5 * i, "remember OS");
            processImpulse(processor, handler, 0);
            check(processor->getTailSamples() == (eq ? 192000 : 48000), "tracking tail");
            click(620);
            check(handler.changes == n + 2 && handler.latency == 40, "tracking off");
            processImpulse(processor, handler, 40);
            check(processor->getTailSamples() == (eq ? 192040 : 48040), "normal tail");
        }
        click(140, 277);
        check(controller->getParamNormalized(shape) == 2. / 3, "select Tanh");
        click(210, 277);
        check(controller->getParamNormalized(shape) == 1. / 3, "select Cubic");
        click(277, 277);
        check(controller->getParamNormalized(shape) == 0, "select Knee");
        click(640, 282);
        SendMessageW(window, WM_TIMER, 1, 0);
        check(controller->getParamNormalized(showCurve) == 1 - curve, "toggle Curve");
        click(640, 365);
        SendMessageW(window, WM_TIMER, 1, 0);
        check(controller->getParamNormalized(emphasisOn) == 1 - eq, "toggle emphasis");
        click(620, 36);
        check(controller->getParamNormalized(zeroLatency) == 1 && processor->getLatencySamples() == 0,
              "tracking after resize");
        click(620, 36);
        check(controller->getParamNormalized(zeroLatency) == 0 && processor->getLatencySamples() == 40,
              "normal after resize");
        auto key = [&](int k) { SendMessageW(window, WM_KEYDOWN, k, 0); };
        auto knob = [&](int id, int x, int y, int keycode) {
            double old = controller->getParamNormalized(id);
            click(x, y);
            key(keycode);
            check(controller->getParamNormalized(id) != old, "moved knob focus");
            key(VK_HOME);
            check(controller->getParamNormalized(id) == old, "knob reset");
        };
        knob(knee, 99, 347, VK_UP);
        int kY = 347;
        knob(bias, 253, kY, VK_UP);
        knob(hpFreq, 398, kY, VK_UP);
        knob(lpFreq, 506, kY, VK_DOWN);
        knob(inputGain, 133, 162, VK_UP);
        knob(threshold, 368, 162, VK_DOWN);
        knob(output, 603, 162, VK_UP);
        click(790, 36);
        check(controller->getParamNormalized(bypass) == 1, "bypass");
        click(790, 36);
        check(controller->getParamNormalized(bypass) == 0, "reenable");
        click(505, 36);
        key(VK_TAB);
        key(VK_SPACE);
        check(processor->getLatencySamples() == 0, "keyboard tracking on");
        key(VK_SPACE);
        check(processor->getLatencySamples() == 40, "keyboard tracking off");
        click(505, 36);
        key(VK_LEFT);
        check(controller->getParamNormalized(oversampling) == 0.5, "keyboard OS");
        key(VK_HOME);
        if (!eq) {
            int x = 295, y = 490 + 156 * (1 - curve);
            SendMessageW(window, WM_LBUTTONDOWN, MK_LBUTTON | MK_CONTROL, point(x, y));
            SendMessageW(window, WM_MOUSEMOVE, MK_LBUTTON | MK_CONTROL, point(x, y - 8));
            SendMessageW(window, WM_LBUTTONUP, 0, point(x, y - 8));
            check(controller->getParamNormalized(aQ) > peakshifter::defaults[aQ],
                  "Ctrl+drag shelf Q in resized graph");
            key(VK_HOME);
            SendMessageW(window, WM_LBUTTONDOWN, MK_LBUTTON, point(x, y));
            SendMessageW(window, WM_MOUSEMOVE, MK_LBUTTON, point(x + 12, y - 8));
            SendMessageW(window, WM_LBUTTONUP, 0, point(x + 12, y - 8));
            check(controller->getParamNormalized(aGain) > defaults[aGain] &&
                      controller->getParamNormalized(aFreq) > defaults[aFreq],
                  "drag shelf point");
            controller->setParamNormalized(aFreq, defaults[aFreq]);
            controller->setParamNormalized(aGain, defaults[aGain]);
            handler.performEdit(aFreq, defaults[aFreq]);
            handler.performEdit(aGain, defaults[aGain]);
            for (int i = 0; i < 2; i++) {
                knob(bands[i].frequency, 192 + 345 * i, y + 112, VK_UP);
                knob(bands[i].gain, 257 + 345 * i, y + 112, VK_UP);
                knob(bands[i].q, 322 + 345 * i, y + 112, VK_UP);
            }
        }
        editor->removed();
        editor->setFrame(nullptr);
        editor->release();
        DestroyWindow(parent);
    }
    // Probe the actual rendered meter columns with a single-channel impulse.
    for (int channels : {1, 2}) {
        processor->setProcessing(false);
        component->setActive(false);
        SpeakerArrangement arrangement = channels == 1 ? SpeakerArr::kMono : SpeakerArr::kStereo;
        check(processor->setBusArrangements(&arrangement, 1, &arrangement, 1) == kResultOk, "bus arrangement");
        check(processor->setupProcessing(setup) == kResultOk && component->setActive(true) == kResultOk &&
                  processor->setProcessing(true) == kResultOk,
              "meter setup");
        handler.pending.clearQueue();
        for (unsigned id = 0; id < peakshifter::parameterCount; ++id) {
            controller->setParamNormalized(id, peakshifter::defaults[id]);
            handler.performEdit(id, peakshifter::defaults[id]);
        }
        auto* editor = controller->createView(ViewType::kEditor);
        HWND parent = CreateWindowExW(0, L"STATIC", L"Meter test", WS_OVERLAPPEDWINDOW, 0, 0, 900, 500, nullptr,
                                      nullptr, GetModuleHandleW(nullptr), nullptr);
        check(editor && parent && editor->attached(parent, kPlatformTypeHWND) == kResultOk, "attach meter view");
        const auto window = GetWindow(parent, GW_CHILD);
        processImpulse(processor, handler, 40, .5f, channels);
        SendMessageW(window, WM_TIMER, 1, 0);
        auto dc = CreateCompatibleDC(nullptr);
        auto screen = GetDC(nullptr);
        auto bitmap = CreateCompatibleBitmap(screen, 864, 432);
        ReleaseDC(nullptr, screen);
        auto prev = SelectObject(dc, bitmap);
        SendMessageW(window, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(dc), 0);
        auto lit = [&](int x) {
            for (int y = 230; y < 250; ++y)
                if (GetRValue(GetPixel(dc, x, y)) > 160)
                    return true;
            return false;
        };
        for (int center : {754, 826}) {
            if (channels == 1)
                check(lit(center) && !lit(center - 10) && !lit(center + 10), "mono peak is centered");
            else
                check(lit(center - 8) && !lit(center + 8), "left impulse only lights left peak");
        }
        SelectObject(dc, prev);
        DeleteObject(bitmap);
        DeleteDC(dc);
        editor->removed();
        editor->release();
        DestroyWindow(parent);
    }
    auto restore = [&](MemoryStream& stream) {
        stream.seek(0, IBStream::kIBSeekSet, nullptr);
        check(component->setState(&stream) == kResultOk, "set state");
        stream.seek(0, IBStream::kIBSeekSet, nullptr);
        check(controller->setComponentState(&stream) == kResultOk, "controller state");
    };
    for (int rate : {44100, 48000, 96000, 192000})
        for (int precision : {int(kSample32), int(kSample64)}) {
            processor->setProcessing(false);
            component->setActive(false);
            setup.sampleRate = rate;
            setup.symbolicSampleSize = precision;
            check(processor->setupProcessing(setup) == kResultOk && component->setActive(true) == kResultOk,
                  "set up rate");
            for (double os : {0., 0.5, 1.})
                for (int tracking : {-1, 0, 1})
                    for (bool dry : {false, true}) {
                        auto v = defaults;
                        v[oversampling] = os;
                        v[zeroLatency] = tracking < 0 ? os == 0 : tracking;
                        v[bias] = 0.75;
                        v[bypass] = dry;
                        v[emphasisOn] = dry;
                        v[bGain] = .75;
                        v[output] = .7;
                        processor->setProcessing(false);
                        MemoryStream state;
                        IBStreamer writer(&state, kLittleEndian);
                        writer.writeInt32(tracking < 0 ? 11 : 12);
                        writer.writeDoubleArray(v.data(), tracking < 0 ? 25 : 26);
                        restore(state);
                        MemoryStream saved;
                        check(component->getState(&saved) == kResultOk, "resave state");
                        restore(saved);
                        check(controller->getParamNormalized(zeroLatency) == v[zeroLatency] &&
                                  controller->getParamNormalized(oversampling) == os &&
                                  controller->getParamNormalized(bias) == 0.75,
                              "migration and round trip");
                        check(processor->getLatencySamples() == reportedLatency(v) &&
                                  processor->getTailSamples() == (dry ? 4 : 1) * rate + reportedLatency(v),
                              "reported tail and latency");
                        processor->setProcessing(true);
                        Engine e;
                        e.prepare(rate);
                        e.reset(v);
                        auto test = [&](auto sample) {
                            using T = decltype(sample);
                            T a[128]{}, b[128]{}, c[128]{}, d[128]{};
                            T* input[] = {a, b};
                            T* output[] = {c, d};
                            AudioBusBuffers in{}, out{};
                            in.numChannels = out.numChannels = 2;
                            if constexpr (sizeof(T) == 4) {
                                in.channelBuffers32 = input;
                                out.channelBuffers32 = output;
                            }
                            else {
                                in.channelBuffers64 = input;
                                out.channelBuffers64 = output;
                            }
                            ProcessData data{};
                            data.numInputs = data.numOutputs = 1;
                            data.inputs = &in;
                            data.outputs = &out;
                            data.numSamples = 128;
                            data.symbolicSampleSize = precision;
                            for (int n = 0; n < 24; ++n) {
                                for (int i = 0; i < 128; ++i) {
                                    a[i] = T(1.5 * sin(2 * pi * 20000 * (128 * n + i) / rate));
                                    b[i] = T(1.5 * sin(2 * pi * 997 * (128 * n + i) / rate));
                                }
                                check(processor->process(data) == kResultOk, "host audio");
                                for (int i = 0; i < 128; ++i) {
                                    check(c[i] == T(e.process(0, a[i])) && d[i] == T(e.process(1, b[i])),
                                          "VST matches standalone");
                                }
                            }
                        };
                        if (precision == kSample32)
                            test(0.f);
                        else
                            test(0.);
                    }
        }
    puts("Passed hidden UI 1x/2x, OS memory, synchronous PDC, v11/v12 recall, 144 host processing cases, tail and "
         "latency.");
    processor->setProcessing(false);
    component->setActive(false);
    controller->setComponentHandler(nullptr);
    editorConnection->disconnect(processorConnection);
    processorConnection->disconnect(editorConnection);
    controller->terminate();
    component->terminate();
    processor = nullptr;
    editorConnection = nullptr;
    processorConnection = nullptr;
    controller->release();
    component->release();
    factory->release();
    check(exitModule(), "release plugin module");
    FreeLibrary(module);
}
