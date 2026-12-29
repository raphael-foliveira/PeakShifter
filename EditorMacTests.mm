#import <AppKit/AppKit.h>
#include "TransferGraph.h"

#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/module.h"
#include <cstdio>
#include <cstring>

using namespace Steinberg;
using namespace Steinberg::Vst;

int main(int argc, char** argv)
{
    if (argc != 2) return 1;
    @autoreleasepool {
        [NSApplication sharedApplication];
        std::string error;
        const auto module = VST3::Hosting::Module::create(argv[1], error);
        if (!module) {
            std::fprintf(stderr, "Load plug-in: %s\n", error.c_str());
            return 1;
        }
        const auto& factory = module->getFactory();
        HostApplication host;
        for (const auto& info : factory.classInfos()) {
            if (info.category() != kVstComponentControllerClass) continue;
            const auto controller = factory.createInstance<IEditController>(info.ID());
            if (!controller || controller->initialize(&host) != kResultOk) break;
            const auto view = owned(controller->createView(ViewType::kEditor));
            ViewRect bounds {};
            bool passed = view && view->getSize(&bounds) == kResultOk &&
                bounds.getWidth() == 600 && bounds.getHeight() == 366;
            if (passed) {
                NSView* parent = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, bounds.getWidth(), bounds.getHeight())];
                passed = view->attached((__bridge void*)parent, kPlatformTypeNSView) == kResultOk;
                if (passed) {
                    passed = parent.subviews.count == 1 && parent.subviews.firstObject.subviews.count > 0;
                    NSButton* toggle = nil;
                    NSButton* tracking = nil;
                    NSSegmentedControl* os = nil;
                    for (NSView* child in parent.subviews.firstObject.subviews) {
                        if ([child isKindOfClass:NSButton.class] && ((NSButton*)child).tag == peakshifter::showCurve)
                            toggle = (NSButton*)child;
                        if ([child isKindOfClass:NSButton.class] && ((NSButton*)child).tag == peakshifter::zeroLatency)
                            tracking = (NSButton*)child;
                        if ([child isKindOfClass:NSSegmentedControl.class] && ((NSSegmentedControl*)child).tag == peakshifter::oversampling)
                            os = (NSSegmentedControl*)child;
                    }
                    passed = passed && tracking && os && os.enabled;
                    [tracking performClick:nil];
                    passed = passed && controller->getParamNormalized(peakshifter::zeroLatency) == 1.0 &&
                        controller->getParamNormalized(peakshifter::oversampling) == 1.0 && !os.enabled;
                    [tracking performClick:nil];
                    passed = passed && controller->getParamNormalized(peakshifter::zeroLatency) == 0.0 &&
                        controller->getParamNormalized(peakshifter::oversampling) == 1.0 && os.enabled;
                    [toggle performClick:nil];
                    passed = passed && toggle && controller->getParamNormalized(peakshifter::showCurve) == 1.0;
                    const auto expanded = owned(controller->createView(ViewType::kEditor));
                    passed = passed && expanded && expanded->getSize(&bounds) == kResultOk &&
                        bounds.getHeight() == 366 + peakshifter::TransferGraph::height;
                    [toggle performClick:nil];
                    passed = passed && controller->getParamNormalized(peakshifter::showCurve) == 0.0;
                    passed = view->removed() == kResultOk && parent.subviews.count == 0 && passed;
                }
            }
            controller->terminate();
            if (passed) {
                std::puts("The macOS editor attached and detached successfully.");
                return 0;
            }
        }
        std::fputs("The macOS editor did not complete the attach/detach check.\n", stderr);
        return 1;
    }
}
