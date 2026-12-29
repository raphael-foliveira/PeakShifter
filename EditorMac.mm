#import <AppKit/AppKit.h>

#include "EmphasisGraph.h"
#include "TransferGraph.h"
#include "Plugin.h"
#include "public.sdk/source/common/pluginview.h"
#include <cstring>

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace peakshifter;

namespace {
constexpr int width = 600, height = 618, compactHeight = 366;
const ViewRect editorRect(0, 0, width, height);
const NSRect baseGraph = {{55, 331}, {510, 164}};
constexpr double graphRange = plotRangeDb;

NSColor* color(double r, double g, double b)
{
    return [NSColor colorWithSRGBRed:r green:g blue:b alpha:1];
}

void panel(NSRect rect, NSColor* fill)
{
    [fill setFill];
    [[NSBezierPath bezierPathWithRoundedRect:rect xRadius:9 yRadius:9] fill];
}

void caption(NSString* text, CGFloat x, CGFloat y, NSColor* ink, CGFloat size = 12)
{
    [text drawAtPoint:NSMakePoint(x, y) withAttributes:@{
        NSFontAttributeName: [NSFont systemFontOfSize:size], NSForegroundColorAttributeName: ink
    }];
}

CGFloat graphY(NSRect graph, double db)
{
    return NSMinY(graph) + NSHeight(graph) * (graphRange - std::clamp(db, -graphRange, graphRange)) / (2 * graphRange);
}

void line(NSPoint a, NSPoint b, NSColor* ink)
{
    [ink setStroke];
    [NSBezierPath strokeLineFromPoint:a toPoint:b];
}

void drawTransfer(const Values& values, double inDb, double outDb)
{
    using Plot = TransferGraph;
    const Plot plot(values);
    const bool off = values[bypass] >= 0.5;
    NSColor* text = color(.75,.82,.79);
    NSColor* grid = color(.21,.29,.28);
    NSColor* trace = off ? color(.97,.75,.49) : color(.61,.93,.83);
    panel(NSMakeRect(16, 248, 568, Plot::height - 4), color(.07,.12,.13));
    if (plot.split()) {
        caption(@"Transfer", 27, 252, text);
        caption(@"+ Positive", 94, 252, trace, 11);
        caption(@"− Negative", 159, 252, color(.97,.75,.49), 11);
    } else {
        caption(@"Transfer   /   Output (dBFS)", 27, 252, text);
    }
    caption(off ? @"Bypassed" : @"Input (dBFS)  →", 465, 252, trace);
    NSString* reading = outDb > -60 ? [NSString stringWithFormat:@"Live OUT  %+.1f dBFS", outDb] : @"Live OUT   —";
    caption(reading, 252, 252, outDb > 0 ? color(.97,.75,.49) : text);
    for (int db = -36; db <= Plot::maximum; db += Plot::step) {
        const auto x = Plot::x(db);
        const auto y = Plot::y(db);
        line(NSMakePoint(x, Plot::top), NSMakePoint(x, Plot::bottom), grid);
        line(NSMakePoint(Plot::left, y), NSMakePoint(Plot::right, y), grid);
        NSString* tick = [NSString stringWithFormat:@"%d", db];
        caption(tick, 28, y - 6, text, 10);
        caption(tick, x - 7, Plot::bottom + 3, text, 10);
    }
    NSBezierPath* unity = [NSBezierPath bezierPath];
    const CGFloat dash[] = {4, 3};
    [unity setLineDash:dash count:2 phase:0];
    [unity moveToPoint:NSMakePoint(Plot::left, Plot::bottom)];
    [unity lineToPoint:NSMakePoint(Plot::right, Plot::top)];
    [color(.47,.55,.54) setStroke];
    [unity stroke];
    NSBezierPath* curve = [NSBezierPath bezierPath];
    [curve moveToPoint:NSMakePoint(Plot::left, plot.pixelY(0))];
    for (int i = 1; i <= Plot::width; ++i)
        [curve lineToPoint:NSMakePoint(Plot::left + i, plot.pixelY(i))];
    [trace setStroke];
    curve.lineWidth = 2;
    [NSGraphicsContext saveGraphicsState];
    NSRectClip(NSMakeRect(Plot::left, Plot::top, Plot::width, Plot::depth));
    if (plot.split()) {
        NSBezierPath* negative = [NSBezierPath bezierPath];
        [negative moveToPoint:NSMakePoint(Plot::left, plot.pixelY(0, true))];
        for (int i = 1; i <= Plot::width; ++i)
            [negative lineToPoint:NSMakePoint(Plot::left + i, plot.pixelY(i, true))];
        [color(.97,.75,.49) setStroke];
        negative.lineWidth = 2;
        [negative stroke];
        [trace setStroke];
    }
    [curve stroke];
    [NSGraphicsContext restoreGraphicsState];
    auto marker = plot.marker(inDb);
    const auto negative = plot.marker(inDb, true);
    const bool negativeOnly = plot.split() && !marker.visible && negative.visible;
    if (negativeOnly) marker = negative;
    if (marker.visible) {
        const auto x = marker.px, y = marker.py;
        NSBezierPath* guide = [NSBezierPath bezierPath];
        [guide setLineDash:dash count:2 phase:0];
        [guide moveToPoint:NSMakePoint(x, y)];
        [guide lineToPoint:NSMakePoint(x, Plot::bottom)];
        [color(.97,.75,.49) setStroke];
        [guide stroke];
        [color(.14,.20,.20) setFill];
        [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(x-6,y-6,12,12)] fill];
        if (plot.split() && negative.visible && std::abs(marker.py - negative.py) > 8) {
            [(negative.outside ? color(1,.4,.34) : color(.97,.75,.49)) setFill];
            [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(x-3,negative.py-3,6,6)] fill];
        }
        NSColor* dot = marker.outside ? color(1,.4,.34) : plot.split() && !negativeOnly ? trace : color(.97,.75,.49);
        [dot setFill];
        [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(x-4,y-4,8,8)] fill];
    }
}

void drawMeter(CGFloat x, NSString* name, const PeakDisplay& meter)
{
    NSColor* text = color(.87,.9,.85);
    caption(name, x, 154, text, 11);
    x += 30;
    panel(NSMakeRect(x, 154, 158, 13), color(.09,.14,.14));
    const int count = static_cast<int>(std::ceil(meter.fraction() * 44));
    for (int i = 0; i < 44; ++i) {
        NSColor* tone = i >= 40 ? color(1,.4,.34) : i >= 36 ? color(.97,.75,.49) : color(.61,.93,.83);
        [(i < count ? tone : color(.24,.31,.3)) setFill];
        NSRectFill(NSMakeRect(x + 2 + 3.5 * i, 156, 2.6, 9));
    }
    NSString* value = meter.held > -60 ? [NSString stringWithFormat:@"%+.1f", meter.held] : @"—";
    caption(value, x + 166, 153, meter.held > 0 ? color(1,.4,.34) : text, 12);
}
}

@interface DundasPeakShifterView : NSView
@property(nonatomic, copy) void (^requestHeight)(int);
- (instancetype)initWithController:(Controller*)controller;
- (void)stop;
@end

@implementation DundasPeakShifterView {
    Controller* _controller;
    Values _values;
    NSRect graph;
    NSInteger _curveHeight;
    NSMutableDictionary<NSNumber*, NSControl*>* _controls;
    NSMutableDictionary<NSNumber*, NSTextField*>* _readouts;
    NSTimer* _timer;
    int _draggedBand;
    NSPoint _grab;
    double _grabFreq, _grabGain, _grabQ;
    BOOL _editingQ;
    double _rate;
    NSInteger _light;
    PeakDisplay _inMeter, _outMeter;
    NSTimeInterval _holdUntil;
}

- (BOOL)isFlipped { return YES; }

- (instancetype)initWithController:(Controller*)controller
{
    self = [super initWithFrame:NSMakeRect(0, 0, width, height)];
    if (!self) return nil;
    _controller = controller;
    graph = baseGraph;
    _values = defaults;
    _rate = controller->curveSampleRate();
    _draggedBand = -1;
    _controls = [NSMutableDictionary dictionary];
    _readouts = [NSMutableDictionary dictionary];
    self.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
    [self addSlider:inputGain label:@"Input" x:36 y:85 length:160];
    [self addSlider:threshold label:@"Threshold" x:220 y:85 length:160];
    [self addSlider:output label:@"Output" x:404 y:85 length:160];
    NSButton* power = [[NSButton alloc] initWithFrame:NSMakeRect(545, 20, 32, 32)];
    power.bordered = NO;
    power.imagePosition = NSImageOnly;
    power.image = [NSImage imageWithSystemSymbolName:@"power" accessibilityDescription:@"Bypass"];
    [power setAccessibilityLabel:@"Bypass"];
    [self registerControl:power forParameter:bypass];
    [self addSegments:shape names:@[@"Tanh", @"Cubic", @"Knee"] frame:NSMakeRect(22, 204, 158, 24)];
    [self addBandKnob:knee label:@"Knee width" center:207 tint:color(.61,.93,.83)];
    _controls[@(knee)].frame = NSMakeRect(188, 197, 38, 38);
    _controls[@(knee)].toolTip = @"Adjust knee width. Right-click for presets.";
    _controls[@(knee)].menu = [self widthPresets];
    _readouts[@(knee)].frame = NSMakeRect(224, 207, 52, 18);
    NSButton* curveButton = [NSButton buttonWithTitle:@"Curve" target:self action:@selector(controlChanged:)];
    [curveButton setButtonType:NSButtonTypePushOnPushOff];
    curveButton.frame = NSMakeRect(276, 202, 76, 28);
    curveButton.toolTip = @"Show or hide the transfer curve";
    [self registerControl:curveButton forParameter:showCurve];
    NSButton* trackingButton = [NSButton buttonWithTitle:@"Zero Lat." target:self action:@selector(controlChanged:)];
    [trackingButton setButtonType:NSButtonTypePushOnPushOff];
    trackingButton.frame = NSMakeRect(352, 202, 75, 28);
    trackingButton.toolTip = @"Zero latency: disable oversampling temporarily for tracking";
    [trackingButton setAccessibilityLabel:@"Zero Latency"];
    [self registerControl:trackingButton forParameter:zeroLatency];
    [self addSegments:oversampling names:@[@"Off", @"2×", @"4×"] frame:NSMakeRect(427, 204, 144, 24)];
    _controls[@(oversampling)].toolTip = @"Oversampling (normal mode)";
    [self addBandKnob:bias label:@"Bias" center:51 tint:color(.61,.93,.83)];
    _controls[@(bias)].frame = NSMakeRect(28, 247, 42, 42);
    _readouts[@(bias)].frame = NSMakeRect(72, 268, 58, 18);
    [self addSlider:hpFreq label:@"High-pass" x:222 y:263 length:150];
    [self addSlider:lpFreq label:@"Low-pass" x:388 y:263 length:170];
    [self addSegments:emphasisOn names:@[@"Off", @"On"] frame:NSMakeRect(111, 301, 105, 23)];
    [self addBand:0 x:42];
    [self addBand:1 x:322];

    _controller->pollMeters();
    [self refresh];
    __weak DundasPeakShifterView* weakView = self;
    _timer = [NSTimer timerWithTimeInterval:0.04 repeats:YES block:^(NSTimer*) { [weakView refresh]; }];
    [NSRunLoop.mainRunLoop addTimer:_timer forMode:NSRunLoopCommonModes];
    return self;
}

- (void)addSlider:(peakshifter::Parameter)id label:(NSString*)label x:(CGFloat)x y:(CGFloat)y length:(CGFloat)length
{
    NSSlider* slider = [[NSSlider alloc] initWithFrame:NSMakeRect(x, y, length, 22)];
    slider.minValue = 0;
    slider.maxValue = 1;
    slider.continuous = YES;
    [slider setAccessibilityLabel:label];
    [self registerControl:slider forParameter:id];
    NSTextField* readout = [NSTextField labelWithString:@""];
    readout.font = [NSFont monospacedDigitSystemFontOfSize:12 weight:NSFontWeightMedium];
    readout.alignment = NSTextAlignmentCenter;
    readout.frame = NSMakeRect(x, y - 18, length, 17);
    _readouts[@(id)] = readout;
    [self addSubview:readout];
}

- (void)addSegments:(peakshifter::Parameter)id names:(NSArray<NSString*>*)names frame:(NSRect)frame
{
    NSSegmentedControl* control = [NSSegmentedControl segmentedControlWithLabels:names
        trackingMode:NSSegmentSwitchTrackingSelectOne target:self action:@selector(controlChanged:)];
    control.frame = frame;
    [self registerControl:control forParameter:id];
}

- (void)addBandKnob:(peakshifter::Parameter)id label:(NSString*)label center:(CGFloat)x tint:(NSColor*)tint
{
    NSSlider* dial = [[NSSlider alloc] initWithFrame:NSMakeRect(x - 21, 524, 42, 42)];
    dial.sliderType = NSSliderTypeCircular;
    dial.minValue = 0;
    dial.maxValue = 1;
    dial.continuous = YES;
    [dial setAccessibilityLabel:label];
    [self registerControl:dial forParameter:id];
    NSTextField* readout = [NSTextField labelWithString:@""];
    readout.font = [NSFont monospacedDigitSystemFontOfSize:11 weight:NSFontWeightMedium];
    readout.textColor = tint;
    readout.alignment = NSTextAlignmentCenter;
    readout.frame = NSMakeRect(x - 29, 570, 58, 18);
    _readouts[@(id)] = readout;
    [self addSubview:readout];
}

- (void)addBand:(unsigned)index x:(CGFloat)x
{
    const auto ids = bands[index];
    NSPopUpButton* menu = [[NSPopUpButton alloc] initWithFrame:NSMakeRect(x, 533, 88, 25) pullsDown:NO];
    menu.font = [NSFont systemFontOfSize:11];
    [menu addItemsWithTitles:@[@"Off", @"Low shelf", @"Bell", @"High shelf"]];
    [menu setAccessibilityLabel:index ? @"Band B type" : @"Band A type"];
    [self registerControl:menu forParameter:ids.type];
    NSColor* tint = index ? color(.97,.75,.49) : color(.61,.93,.83);
    [self addBandKnob:ids.frequency label:(index ? @"Band B frequency" : @"Band A frequency") center:x + 116 tint:tint];
    [self addBandKnob:ids.gain label:(index ? @"Band B gain" : @"Band A gain") center:x + 174 tint:tint];
    [self addBandKnob:ids.q label:(index ? @"Band B Q" : @"Band A Q") center:x + 232 tint:tint];
}

- (void)registerControl:(NSControl*)control forParameter:(peakshifter::Parameter)id
{
    control.tag = id;
    control.target = self;
    control.action = @selector(controlChanged:);
    _controls[@(id)] = control;
    [self addSubview:control];
}

- (void)setParameter:(peakshifter::Parameter)id value:(double)value
{
    value = std::clamp(value, 0.0, 1.0);
    _controller->setParamNormalized(id, value);
    _controller->performEdit(id, value);
}

- (void)kneePreset:(NSMenuItem*)item
{
    [self applyWidth:item.tag / 100.0];
}

- (void)applyWidth:(double)value
{
    if (!_controller) return;
    const int mode = clipIndex(_controller->getParamNormalized(shape));
    if (clipButton(mode) != 2) return;
    if (mode == 3) {
        _controller->beginEdit(shape);
        [self setParameter:shape value:clipValue(2)];
        _controller->endEdit(shape);
    }
    _controller->beginEdit(knee);
    [self setParameter:knee value:value];
    _controller->endEdit(knee);
    [self refresh];
}

- (NSMenu*)widthPresets
{
    NSMenu* menu = [[NSMenu alloc] initWithTitle:@"Knee width"];
    for (int percent : {0, 10, 25, 50, 75, 100}) {
        NSString* title = [NSString stringWithFormat:@"%d%%%@", percent,
            percent == 0 ? @"  Hard" : percent == 25 ? @"  Soft" : @""];
        NSMenuItem* item = [menu addItemWithTitle:title action:@selector(kneePreset:) keyEquivalent:@""];
        item.tag = percent;
        item.target = self;
    }
    return menu;
}

- (void)controlChanged:(NSControl*)sender
{
    const auto id = static_cast<peakshifter::Parameter>(sender.tag);
    double value = sender.doubleValue;
    if (id == knee) {
        [self applyWidth:value];
        return;
    }
    if (id == bypass) {
        value = _controller->getParamNormalized(bypass) >= 0.5 ? 0.0 : 1.0;
    } else if ([sender isKindOfClass:NSSegmentedControl.class]) {
        NSSegmentedControl* seg = (NSSegmentedControl*)sender;
        value = id == shape ? clipValue(static_cast<int>(seg.selectedSegment)) : double(seg.selectedSegment) / (seg.segmentCount - 1);
    } else if ([sender isKindOfClass:NSPopUpButton.class]) {
        value = ((NSPopUpButton*)sender).indexOfSelectedItem / 3.0;
    }
    _controller->beginEdit(id);
    [self setParameter:id value:value];
    _controller->endEdit(id);
    [self refresh];
}

- (void)refresh
{
    if (!_controller) return;
    auto values = defaults;
    for (unsigned id = 0; id < parameterCount; ++id)
        values[id] = _controller->getParamNormalized(id);
    const bool enabled = values[emphasisOn] >= 0.5;
    const NSInteger offset = values[showCurve] >= 0.5 ? TransferGraph::height : 0;
    if (!_timer || enabled != (_values[emphasisOn] >= 0.5) || offset != _curveHeight) {
        if (offset != _curveHeight) {
            [self finishDrag];
            for (NSView* child in self.subviews) {
                NSRect frame = child.frame;
                if (NSMinY(frame) >= 240) {
                    frame.origin.y += offset - _curveHeight;
                    child.frame = frame;
                }
            }
            _curveHeight = offset;
            graph = NSOffsetRect(baseGraph, 0, offset);
        }
        if (!enabled) [self finishDrag];
        for (const auto& ids : bands) {
            for (auto id : {ids.type, ids.frequency, ids.gain, ids.q}) {
                _controls[@(id)].hidden = !enabled;
                _readouts[@(id)].hidden = !enabled;
            }
        }
        if (self.requestHeight) self.requestHeight(int((enabled ? height : compactHeight) + offset));
    }
    for (NSNumber* key in _controls) {
        unsigned id = key.unsignedIntValue;
        NSControl* control = _controls[key];
        if (id == knee) continue;
        if (id == bypass) {
            NSButton* power = (NSButton*)control;
            if (!power.toolTip || values[id] != _values[id]) {
                const bool off = values[id] >= 0.5;
                power.contentTintColor = off ? color(.97,.75,.49) : color(.61,.93,.83);
                power.toolTip = off ? @"Enable processing" : @"Bypass processing";
                [power setAccessibilityLabel:power.toolTip];
            }
        } else if ([control isKindOfClass:NSSegmentedControl.class]) {
            NSSegmentedControl* seg = (NSSegmentedControl*)control;
            if (id == oversampling) seg.enabled = values[zeroLatency] < 0.5;
            seg.selectedSegment = id == shape ? clipButton(clipIndex(values[id])) : std::lround(values[id] * (seg.segmentCount - 1));
        } else if ([control isKindOfClass:NSPopUpButton.class]) {
            [(NSPopUpButton*)control selectItemAtIndex:static_cast<NSInteger>(bandType(values[id]))];
            control.enabled = enabled;
        } else {
            control.doubleValue = values[id];
        }
    }
    for (const auto& ids : bands) {
        const bool active = enabled && bandType(values[ids.type]) != BandType::off;
        for (auto id : {ids.frequency, ids.gain, ids.q}) {
            [_controls[@(id)] setEnabled:active];
            _readouts[@(id)].alphaValue = active ? 1 : 0.45;
        }
        const double hz = plain(ids.frequency, values[ids.frequency]);
        _readouts[@(ids.frequency)].stringValue = hz >= 1000
            ? [NSString stringWithFormat:@"%.2fk", hz / 1000] : [NSString stringWithFormat:@"%.0f Hz", hz];
        _readouts[@(ids.gain)].stringValue = [NSString stringWithFormat:@"%+.1f dB", plain(ids.gain, values[ids.gain])];
    }
    const int mode = clipIndex(values[shape]);
    const double widthValue = mode == 3 ? 0 : values[knee];
    _controls[@(knee)].enabled = clipButton(mode) == 2;
    _controls[@(knee)].doubleValue = widthValue;
    _readouts[@(knee)].stringValue = clipButton(mode) != 2 ? @"—" : widthValue == 0 ? @"Hard"
        : [NSString stringWithFormat:@"%.1f%%", widthValue * 100];
    _readouts[@(bias)].stringValue = [NSString stringWithFormat:@"%.1f%%", plain(bias, values[bias])];
    _readouts[@(inputGain)].stringValue = [NSString stringWithFormat:@"Input  %+.1f dB", plain(inputGain, values[inputGain])];
    _readouts[@(threshold)].stringValue = [NSString stringWithFormat:@"Threshold  %.1f dBFS", plain(threshold, values[threshold])];
    _readouts[@(output)].stringValue = [NSString stringWithFormat:@"Output  %+.1f dB", plain(output, values[output])];
    for (auto id : {aQ, bQ})
        _readouts[@(id)].stringValue = [NSString stringWithFormat:@"Q %.2f", plain(id, values[id])];
    for (auto id : {hpFreq, lpFreq}) {
        NSString* name = id == hpFreq ? @"High-pass" : @"Low-pass";
        _readouts[@(id)].stringValue = cutEnabled(id, values[id])
            ? [NSString stringWithFormat:@"%@   %.0f Hz", name, plain(id, values[id])]
            : [NSString stringWithFormat:@"%@   Off", name];
    }
    const auto now = NSProcessInfo.processInfo.systemUptime;
    const auto levels = _controller->pollMeters();
    const bool inChanged = _inMeter.update(levels.input, now);
    const bool outChanged = _outMeter.update(levels.output, now);
    const double reduction = levels.reduction;
    const auto db = -20.0 * std::log10(std::max(1e-9, 1.0 - reduction));
    const NSInteger next = db >= 6 ? 4 : db >= 3 ? 3 : db >= 1 ? 2 : reduction > 0 ? 1 : 0;
    const auto oldLight = _light;
    if (values[bypass] >= 0.5) _light = 0;
    else if (next >= _light || now >= _holdUntil) {
        _light = next;
        _holdUntil = now + 0.16;
    }
    const double rate = _controller->curveSampleRate();
    if (values != _values || rate != _rate) {
        _values = values;
        _rate = rate;
        self.needsDisplay = YES;
    } else if (oldLight != _light || inChanged || outChanged) {
        [self setNeedsDisplayInRect:NSMakeRect(14, 145, 572, 35)];
        if (_curveHeight) [self setNeedsDisplayInRect:NSMakeRect(14, 248, 572, TransferGraph::height)];
    }
}

- (NSPoint)bandPoint:(unsigned)index
{
    const auto ids = bands[index];
    const double db = plain(ids.gain, _values[ids.gain]);
    const bool bell = bandType(_values[ids.type]) == BandType::bell;
    return NSMakePoint(NSMinX(graph) + _values[ids.frequency] * NSWidth(graph), graphY(graph, bell ? db : db * 0.5));
}

- (void)drawRect:(NSRect)dirty
{
    [super drawRect:dirty];
    NSColor* text = color(.87, .9, .85);
    NSColor* grid = color(.21, .29, .28);
    NSColor* mint = color(.61, .93, .83);
    NSColor* amber = color(.97, .75, .49);
    panel(self.bounds, color(.12, .16, .16));
    panel(NSMakeRect(14, 14, 572, 168), color(.18, .24, .24));
    const std::array<NSColor*, 5> lights {color(.12,.16,.16), color(.3,.88,.51),
        color(.96,.87,.33), color(1,.64,.29), color(.96,.36,.32)};
    [lights[_light] setFill];
    [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(294, 155, 12, 12)] fill];
    drawMeter(35, @"IN", _inMeter);
    drawMeter(335, @"OUT", _outMeter);
    if (NSMaxY(dirty) < 190) return;
    if (_curveHeight) drawTransfer(_values, _inMeter.level, _outMeter.level);
    caption(@"Bias", 87, 249 + _curveHeight, text);
    caption(@"Filters", 151, 263 + _curveHeight, text);
    caption(@"Emphasis", 23, 304 + _curveHeight, text, 14);
    if (_values[emphasisOn] < 0.5) return;
    panel(graph, color(.07, .12, .13));
    for (int db = -plotRangeDb; db <= plotRangeDb; db += plotStepDb) {
        const auto y = graphY(graph, db);
        line(NSMakePoint(NSMinX(graph), y), NSMakePoint(NSMaxX(graph), y), db == 0 ? text : grid);
        caption([NSString stringWithFormat:@"%+d", db], 25, y - 6, text, 10);
    }
    for (const auto f : {20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000}) {
        const auto x = NSMinX(graph) + toLog(f, 20, 20000) * NSWidth(graph);
        line(NSMakePoint(x, NSMinY(graph)), NSMakePoint(x, NSMaxY(graph)), grid);
        NSString* label = f < 1000 ? [NSString stringWithFormat:@"%d", f] : [NSString stringWithFormat:@"%dk", f / 1000];
        caption(label, x - 8, NSMaxY(graph) + 4, text, 10);
    }
    const bool emph = _values[emphasisOn] >= 0.5;
    const bool hp = cutEnabled(hpFreq, _values[hpFreq]), lp = cutEnabled(lpFreq, _values[lpFreq]);
    const auto filters = emphasisFilters(_rate, effectiveMode(_values), _values);
    const auto cuts = cutFilters(_rate, _values);
    NSBezierPath* pre = [NSBezierPath bezierPath];
    NSBezierPath* post = [NSBezierPath bezierPath];
    NSBezierPath* cut = [NSBezierPath bezierPath];
    const double maxPosition = std::clamp(toLog(_rate * 0.5, 20, 20000), 0.0, 1.0);
    for (unsigned i = 0; i <= 256; ++i) {
        const double position = i * maxPosition / 256.0;
        const auto hz = fromLog(position, 20, 20000);
        const auto x = NSMinX(graph) + position * NSWidth(graph);
        const auto db = responseDb(filters.sections[0], filters.rate, hz) + responseDb(filters.sections[1], filters.rate, hz);
        const auto cutsDb = (hp ? responseDb(cuts[0], _rate, hz) : 0.0) + (lp ? responseDb(cuts[1], _rate, hz) : 0.0);
        if (i == 0) {
            [pre moveToPoint:NSMakePoint(x, graphY(graph, db))];
            [post moveToPoint:NSMakePoint(x, graphY(graph, -db))];
            [cut moveToPoint:NSMakePoint(x, graphY(graph, cutsDb))];
        } else {
            [pre lineToPoint:NSMakePoint(x, graphY(graph, db))];
            [post lineToPoint:NSMakePoint(x, graphY(graph, -db))];
            [cut lineToPoint:NSMakePoint(x, graphY(graph, cutsDb))];
        }
    }
    if (hp || lp) {
        const CGFloat dots[] {1, 4};
        [cut setLineDash:dots count:2 phase:0];
        [color(.68,.8,.94) setStroke];
        [cut stroke];
    }
    if (emph) {
        const CGFloat dashes[] {5, 3};
        [post setLineDash:dashes count:2 phase:0];
        [amber setStroke];
        [post stroke];
        [mint setStroke];
        pre.lineWidth = 2;
        [pre stroke];
        for (unsigned i = 0; i < bands.size(); ++i) {
            if (bandType(_values[bands[i].type]) == BandType::off) continue;
            const NSPoint pt = [self bandPoint:i];
            [(i ? amber : mint) setFill];
            [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(pt.x - 8, pt.y - 8, 16, 16)] fill];
            caption(i ? @"B" : @"A", pt.x - 3.5, pt.y - 7, color(.06,.15,.14), 10);
        }
    }
    caption(@"A", 26, 538 + _curveHeight, mint);
    caption(@"B", 306, 538 + _curveHeight, amber);
}

- (void)mouseDown:(NSEvent*)event
{
    if (_values[emphasisOn] < 0.5) return;
    _grab = [self convertPoint:event.locationInWindow fromView:nil];
    double nearest = 12.0;
    for (unsigned i = 0; i < bands.size(); ++i) {
        if (bandType(_values[bands[i].type]) == BandType::off) continue;
        const NSPoint pt = [self bandPoint:i];
        const auto distance = std::hypot(_grab.x - pt.x, _grab.y - pt.y);
        if (distance < nearest) {
            _draggedBand = static_cast<int>(i);
            nearest = distance;
        }
    }
    if (_draggedBand < 0) return;
    const auto ids = bands[_draggedBand];
    _editingQ = (event.modifierFlags & NSEventModifierFlagControl) != 0;
    if (_editingQ) {
        _grabQ = _values[ids.q];
        _controller->beginEdit(ids.q);
        if (event.clickCount == 2) {
            [self setParameter:ids.q value:defaults[ids.q]];
            [self finishDrag];
            [self refresh];
        }
        return;
    }
    _grabFreq = _values[ids.frequency];
    _grabGain = _values[ids.gain];
    _controller->beginEdit(ids.frequency);
    _controller->beginEdit(ids.gain);
    if (event.clickCount == 2) {
        [self setParameter:ids.gain value:defaults[ids.gain]];
        [self finishDrag];
        [self refresh];
    }
}

- (void)mouseDragged:(NSEvent*)event
{
    if (_draggedBand < 0) return;
    const auto ids = bands[_draggedBand];
    const auto point = [self convertPoint:event.locationInWindow fromView:nil];
    if (_editingQ) {
        const double range = event.modifierFlags & NSEventModifierFlagShift ? 900.0 : 160.0;
        [self setParameter:ids.q value:_grabQ + (_grab.y - point.y) / range];
        [self refresh];
        return;
    }
    const double fine = event.modifierFlags & NSEventModifierFlagShift ? 0.2 : 1;
    const bool bell = bandType(_values[ids.type]) == BandType::bell;
    [self setParameter:ids.frequency value:_grabFreq + (point.x - _grab.x) * fine / NSWidth(graph)];
    [self setParameter:ids.gain value:_grabGain + (_grab.y - point.y) * fine / NSHeight(graph) * graphGainScale(bell)];
    [self refresh];
}

- (void)finishDrag
{
    if (_draggedBand < 0) return;
    const auto ids = bands[_draggedBand];
    if (_editingQ) {
        _controller->endEdit(ids.q);
        _editingQ = NO;
    } else {
        _controller->endEdit(ids.frequency);
        _controller->endEdit(ids.gain);
    }
    _draggedBand = -1;
}

- (void)mouseUp:(NSEvent*)event { [self finishDrag]; }

// AppKit can route Control-click through the secondary mouse handlers.
- (void)rightMouseDown:(NSEvent*)event
{
    if (event.modifierFlags & NSEventModifierFlagControl) [self mouseDown:event];
    else [super rightMouseDown:event];
}
- (void)rightMouseDragged:(NSEvent*)event
{
    if (_editingQ) [self mouseDragged:event];
    else [super rightMouseDragged:event];
}
- (void)rightMouseUp:(NSEvent*)event
{
    if (_editingQ) [self finishDrag];
    else [super rightMouseUp:event];
}

- (void)stop
{
    self.requestHeight = nil;
    [self finishDrag];
    [_timer invalidate];
    _timer = nil;
    _controller = nullptr;
}
@end

namespace peakshifter {
namespace {
class EditorMac final : public CPluginView {
public:
    explicit EditorMac(Controller* controller) : CPluginView(&editorRect), owner(controller)
    {
        if (owner->getParamNormalized(emphasisOn) < 0.5) rect.bottom = compactHeight;
        if (owner->getParamNormalized(showCurve) >= 0.5) rect.bottom += TransferGraph::height;
    }
    ~EditorMac() override { removed(); }

    tresult PLUGIN_API isPlatformTypeSupported(FIDString type) override
    {
        return type && std::strcmp(type, kPlatformTypeNSView) == 0 ? kResultTrue : kResultFalse;
    }

    tresult PLUGIN_API attached(void* parent, FIDString type) override
    {
        if (!parent || view || isPlatformTypeSupported(type) != kResultTrue) return kResultFalse;
        view = [[DundasPeakShifterView alloc] initWithController:owner.get()];
        if (!view) return kResultFalse;
        [view setFrameSize:NSMakeSize(width, rect.getHeight())];
        view.requestHeight = ^(int h) {
            ViewRect desired(0, 0, width, h);
            if (this->plugFrame) this->plugFrame->resizeView(this, &desired);
        };
        [(__bridge NSView*)parent addSubview:view];
        return CPluginView::attached(parent, type);
    }

    tresult PLUGIN_API removed() override
    {
        [view stop];
        [view removeFromSuperview];
        view = nil;
        return CPluginView::removed();
    }

    tresult PLUGIN_API onSize(ViewRect* size) override
    {
        if (!size || size->getWidth() != width ||
            (size->getHeight() != height && size->getHeight() != compactHeight &&
             size->getHeight() != height + TransferGraph::height && size->getHeight() != compactHeight + TransferGraph::height)) return kInvalidArgument;
        [view setFrameSize:NSMakeSize(width, size->getHeight())];
        return CPluginView::onSize(size);
    }

private:
    IPtr<Controller> owner;
    DundasPeakShifterView* view = nil;
};
}

IPlugView* PLUGIN_API Controller::createView(FIDString type)
{
    return type && std::strcmp(type, ViewType::kEditor) == 0 ? new EditorMac(this) : nullptr;
}
}
