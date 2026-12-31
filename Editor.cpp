#include "Plugin.h"
#include "EmphasisGraph.h"
#include "TransferGraph.h"
#include "public.sdk/source/common/pluginview.h"
#include <windows.h>
#include <windowsx.h>
#include <objidl.h>
#include <gdiplus.h>
#include <cstring>
#include <cwchar>
#include <memory>
#include <string>

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace Gdiplus;

namespace peakshifter
{
namespace
{

constexpr int width = 864, compactHeight = 432, height = compactHeight + 244;
constexpr wchar_t windowClass[] = L"PeakShifterEditor_2C771D4E";
const ViewRect initialRect(0, 0, width, height);
enum class ClipLight
{
    off,
    green,
    yellow,
    amber,
    red
};
const Color clipLightColors[]{{33, 46, 44}, {76, 224, 129}, {245, 222, 83}, {255, 163, 75}, {244, 91, 81}};
const double yellowReduction = 1.0 - gain(-1.0);
const double amberReduction = 1.0 - gain(-3.0);
const double redReduction = 1.0 - gain(-6.0);
constexpr ULONGLONG clipLightHoldMs = 160;

ClipLight clipLightFor(double reduction)
{
    if (reduction >= redReduction)
        return ClipLight::red;
    if (reduction >= amberReduction)
        return ClipLight::amber;
    if (reduction >= yellowReduction)
        return ClipLight::yellow;
    return reduction > 0.0 ? ClipLight::green : ClipLight::off;
}

constexpr std::array<unsigned, 21> order{oversampling, zeroLatency, bypass, inputGain, threshold, output,     shape,
                                         knee,         bias,        hpFreq, lpFreq,    showCurve, emphasisOn, aType,
                                         aFreq,        aGain,       aQ,     bType,     bFreq,     bGain,      bQ};
constexpr std::array<const wchar_t*, 4> typeNames{L"Off", L"Low shelf", L"Bell", L"High shelf"};
constexpr float clipX = 106, clipCell = 72, modeRow = 265, osX = 375, osCell = 54;
constexpr float powerX = 790, powerY = 36;
constexpr float graphTop = 410, plotLeft = 64, plotTop = graphTop + 17, plotWidth = 633, plotHeight = 126;
constexpr float bandRow = graphTop + 197;
constexpr float railMid = 790, barTop = 125;
const RectF curveButton(568, 254, 152, 68), emphasisSwitch(568, 332, 152, 68), trackingButton(560, 20, 146, 32);
struct Dial {
    Parameter id;
    float x, y, r;
    const wchar_t* name;
};
constexpr Dial dials[]{{inputGain, 133, 162, 49, L"Input"}, {threshold, 368, 162, 49, L"Threshold"},
                       {output, 603, 162, 49, L"Output"},   {knee, 99, 347, 25, L"Knee"},
                       {bias, 253, 347, 25, L"Bias"},       {hpFreq, 398, 347, 25, L"High-pass"},
                       {lpFreq, 506, 347, 25, L"Low-pass"}};
constexpr float bandX(unsigned i)
{
    return 30 + i * 345.f;
}
constexpr float bandKnobX(unsigned i, unsigned k)
{
    return bandX(i) + 162 + k * 65;
}
constexpr auto bandKnobs(unsigned i)
{
    const auto b = bands[i];
    return std::array<Parameter, 3>{b.frequency, b.gain, b.q};
}
bool stepped(unsigned id)
{
    return id == shape || id == oversampling || id == bypass || id == aType || id == bType || id == emphasisOn ||
           id == showCurve || id == zeroLatency;
}

const Color back(15, 19, 26), panel(25, 31, 41), field(34, 42, 54), edge(49, 60, 75), white(238, 244, 249),
    dim(164, 178, 196), muted(110, 128, 149), mint(96, 232, 196), lilac(186, 157, 255), gold(255, 185, 98),
    ice(119, 191, 252), salmon(255, 130, 126);
using Str = std::wstring;
Color fade(Color c, int alpha)
{
    return Color(BYTE(alpha), c.GetR(), c.GetG(), c.GetB());
}
Color shade(Color c, float factor)
{
    auto channel = [factor](BYTE v) { return BYTE(std::min(255.f, v * factor)); };
    return Color(channel(c.GetR()), channel(c.GetG()), channel(c.GetB()));
}
Str num(double x, int digits = 1)
{
    wchar_t buf[40];
    swprintf_s(buf, L"%.*f", digits, x);
    return buf;
}
void roundedPath(GraphicsPath& path, float x, float y, float w, float h, float r)
{
    path.AddArc(x, y, r, r, 180.f, 90.f);
    path.AddArc(x + w - r, y, r, r, 270.f, 90.f);
    path.AddArc(x + w - r, y + h - r, r, r, 0.f, 90.f);
    path.AddArc(x, y + h - r, r, r, 90.f, 90.f);
    path.CloseFigure();
}

void rounded(Graphics& canvas, float x, float y, float w, float h, float r, Color fill, Color edge)
{
    GraphicsPath path;
    roundedPath(path, x, y, w, h, r);
    SolidBrush brush(fill);
    Pen pen(edge);
    canvas.FillPath(&brush, &path);
    canvas.DrawPath(&pen, &path);
}

struct Art {
    Graphics& g;
    void box(float x, float y, float w, float h, Color fill, Color rim, float radius = 12)
    {
        rounded(g, x, y, w, h, radius, fill, rim);
    }
    void text(const Str& t, float x, float y, float w, float h, float size, Color c, bool bold = false,
              bool center = true)
    {
        Font font(L"Segoe UI", size, bold ? FontStyleBold : FontStyleRegular, UnitPixel);
        SolidBrush brush(c);
        StringFormat fmt;
        fmt.SetAlignment(center ? StringAlignmentCenter : StringAlignmentNear);
        fmt.SetLineAlignment(StringAlignmentCenter);
        fmt.SetFormatFlags(StringFormatFlagsNoWrap | StringFormatFlagsNoClip);
        g.DrawString(t.c_str(), -1, &font, RectF(x, y, w, h), &fmt, &brush);
    }
    void line(float x, float y, float u, float v, Color c, float w = 1)
    {
        Pen p(c, w);
        p.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
        g.DrawLine(&p, x, y, u, v);
    }
    void dot(float x, float y, float r, Color fill, Color rim, float w = 1)
    {
        SolidBrush b(fill);
        Pen p(rim, w);
        g.FillEllipse(&b, x - r, y - r, 2 * r, 2 * r);
        g.DrawEllipse(&p, x - r, y - r, 2 * r, 2 * r);
    }
    void power(float x, float y, Color c)
    {
        Pen p(c, 1.8f);
        p.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
        g.DrawArc(&p, x - 6.f, y - 5.5f, 12.f, 12.f, -53.f, 286.f);
        line(x, y - 7, x, y - .5f, c, 1.8f);
    }
};

struct StageDisplay {
    PeakDisplay left, right;
    double held() const { return std::max(left.held, right.held); }
    double level() const { return std::max(left.level, right.level); }
    bool over() const { return held() > 0; }
    bool update(const double peaks[2], bool mono, double time)
    {
        const bool changed = left.update(peaks[0], time);
        if (mono)
            right = {};
        return right.update(mono ? 0 : peaks[1], time) || changed;
    }
};
class Editor final : public CPluginView {
  public:
    explicit Editor(Controller* owner) : CPluginView(&initialRect), controller(owner)
    {
        compact = owner->getParamNormalized(emphasisOn) < 0.5;
        curveVisible = owner->getParamNormalized(showCurve) >= 0.5;
        rect.bottom = logicalHeight();
    }
    ~Editor() override { close(); }

    tresult PLUGIN_API isPlatformTypeSupported(FIDString type) override
    {
        return type && std::strcmp(type, kPlatformTypeHWND) == 0 ? kResultTrue : kResultFalse;
    }

    tresult PLUGIN_API attached(void* parent, FIDString type) override
    {
        if (!parent || window || isPlatformTypeSupported(type) != kResultTrue)
            return kResultFalse;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           windowClass, &instance);
        if (!instance)
            return kResultFalse;
        WNDCLASSW wc{};
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = dispatch;
        wc.hInstance = instance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = windowClass;
        if (!RegisterClassW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
            return kResultFalse;
        GdiplusStartupInput startup;
        if (GdiplusStartup(&graphicsToken, &startup, nullptr) != Ok)
            return kResultFalse;
        window =
            CreateWindowExW(0, windowClass, L"PeakShifter", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, 0,
                            rect.getWidth(), rect.getHeight(), static_cast<HWND>(parent), nullptr, instance, this);
        if (!window) {
            close();
            return kResultFalse;
        }
        mono = controller->pollMeters().mono;
        inMeter = outMeter = {};
        clipLight = ClipLight::off;
        clipLightHeldUntil = 0;
        SetTimer(window, 1, 40, nullptr);
        return CPluginView::attached(parent, type);
    }

    tresult PLUGIN_API removed() override
    {
        close();
        return CPluginView::removed();
    }

    tresult PLUGIN_API onSize(ViewRect* size) override
    {
        if (!size || size->getWidth() <= 0 || size->getHeight() <= 0)
            return kInvalidArgument;
        if (window)
            SetWindowPos(window, nullptr, 0, 0, size->getWidth(), size->getHeight(),
                         SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        return CPluginView::onSize(size);
    }

  private:
    static LRESULT CALLBACK dispatch(HWND hwnd, UINT message, WPARAM w, LPARAM l)
    {
        if (message == WM_NCCREATE) {
            auto* editor = static_cast<Editor*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(editor));
            editor->window = hwnd;
        }
        auto* editor = reinterpret_cast<Editor*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        return editor ? editor->handle(hwnd, message, w, l) : DefWindowProcW(hwnd, message, w, l);
    }

    LRESULT handle(HWND hwnd, UINT message, WPARAM w, LPARAM l)
    {
        switch (message) {
            case WM_PAINT: {
                PAINTSTRUCT paint;
                HDC dc = BeginPaint(hwnd, &paint);
                draw(dc);
                EndPaint(hwnd, &paint);
                return 0;
            }
            case WM_PRINTCLIENT:
                draw(reinterpret_cast<HDC>(w));
                return 0;
            case WM_ERASEBKGND:
                return 1;
            case WM_TIMER:
                syncLayout();
                updateClipLight();
                if (displayRate != controller->curveSampleRate())
                    invalidate();
                for (unsigned id = 0; id < parameterCount; ++id) {
                    if (displayed[id] != controller->getParamNormalized(id)) {
                        invalidate();
                        break;
                    }
                }
                return 0;
            case WM_LBUTTONDOWN:
            case WM_LBUTTONDBLCLK: {
                const int mouseX = GET_X_LPARAM(l), mouseY = GET_Y_LPARAM(l);
                const int graphBand = hitBand(logicalX(mouseX), mouseY / verticalScale() - curveHeight());
                if (graphBand >= 0) {
                    SetFocus(hwnd);
                    const auto band = bands[graphBand];
                    const bool editQ = (w & MK_CONTROL) != 0;
                    focused = editQ ? band.q : band.gain;
                    if (message == WM_LBUTTONDBLCLK) {
                        edit(focused, defaults[focused]);
                    }
                    else if (editQ) {
                        beginKnobDrag(hwnd, band.q, mouseY);
                    }
                    else {
                        draggedBand = graphBand;
                        grabX = logicalX(mouseX);
                        grabY = mouseY / verticalScale();
                        grabFrequency = controller->getParamNormalized(band.frequency);
                        grabGain = controller->getParamNormalized(band.gain);
                        controller->beginEdit(band.frequency);
                        controller->beginEdit(band.gain);
                        SetCapture(hwnd);
                    }
                    invalidate();
                    return 0;
                }
                const int id = hit(mouseX, mouseY);
                if (id < 0)
                    return 0;
                SetFocus(hwnd);
                focused = id;
                if (id == bypass || id == emphasisOn || id == showCurve || id == zeroLatency) {
                    if (message == WM_LBUTTONDOWN)
                        edit(id, 1.0 - controller->getParamNormalized(id));
                }
                else if (id == aType || id == bType) {
                    if (message == WM_LBUTTONDOWN)
                        chooseBandType(hwnd, id);
                }
                else if (id == shape || id == oversampling) {
                    if (message == WM_LBUTTONDOWN) {
                        const double x = logicalX(mouseX);
                        if (id == oversampling)
                            edit(id, std::clamp(static_cast<int>((x - osX) / osCell), 0, 2) / 2.0);
                        else
                            edit(id, clipValue(std::clamp(static_cast<int>((x - clipX) / clipCell), 0, 2)));
                    }
                }
                else if (message == WM_LBUTTONDBLCLK) {
                    edit(id, defaults[id]);
                }
                else {
                    beginKnobDrag(hwnd, id, mouseY);
                }
                invalidate();
                return 0;
            }
            case WM_MOUSEMOVE:
                if (draggedBand >= 0) {
                    const auto band = bands[draggedBand];
                    const double x = logicalX(GET_X_LPARAM(l)), y = GET_Y_LPARAM(l) / verticalScale();
                    const double fine = (w & MK_SHIFT) ? 0.2 : 1.0;
                    const bool bell = bandType(controller->getParamNormalized(band.type)) == BandType::bell;
                    setValue(band.frequency, grabFrequency + (x - grabX) * fine / plotWidth);
                    setValue(band.gain, grabGain + (grabY - y) * fine / plotHeight * graphGainScale(bell));
                }
                else if (dragging >= 0) {
                    const int y = GET_Y_LPARAM(l);
                    const double range = (w & MK_SHIFT ? 900.0 : 160.0) * verticalScale();
                    dragValue = std::clamp(dragValue + (lastY - y) / range, 0.0, 1.0);
                    lastY = y;
                    setValue(dragging, dragValue);
                }
                return 0;
            case WM_LBUTTONUP:
                endDrag();
                if (GetCapture() == hwnd)
                    ReleaseCapture();
                return 0;
            case WM_CAPTURECHANGED:
                endDrag();
                return 0;
            case WM_RBUTTONUP:
                if (hit(GET_X_LPARAM(l), GET_Y_LPARAM(l)) == knee) {
                    chooseKnee(hwnd);
                    return 0;
                }
                break;
            case WM_MOUSEWHEEL: {
                POINT point{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
                ScreenToClient(hwnd, &point);
                const int id = hit(point.x, point.y);
                if (id >= 0 && !stepped(id)) {
                    const double increment = GET_KEYSTATE_WPARAM(w) & MK_SHIFT ? 0.003 : 0.02;
                    edit(id, controlValue(id) + increment * GET_WHEEL_DELTA_WPARAM(w) / WHEEL_DELTA);
                    return 0;
                }
                break;
            }
            case WM_GETDLGCODE:
                return DLGC_WANTARROWS | DLGC_WANTTAB;
            case WM_SETFOCUS:
            case WM_KILLFOCUS:
                invalidate();
                return 0;
            case WM_KEYDOWN:
                if (w == VK_TAB) {
                    focusNext(GetKeyState(VK_SHIFT) < 0);
                    invalidate();
                    return 0;
                }
                if (focused == knee && enabled(knee) && (w == VK_SPACE || w == VK_RETURN)) {
                    chooseKnee(hwnd);
                    return 0;
                }
                if (focused >= 0 && enabled(focused) && stepped(focused) && (w == VK_SPACE || w == VK_RETURN)) {
                    if (focused == shape) {
                        edit(shape,
                             clipValue((clipButton(clipIndex(controller->getParamNormalized(shape))) + 1) % 3));
                        return 0;
                    }
                    const int steps = choiceSteps(focused);
                    const int next =
                        (static_cast<int>(std::lround(controller->getParamNormalized(focused) * steps)) + 1) %
                        (steps + 1);
                    edit(focused, next / static_cast<double>(steps));
                    return 0;
                }
                if (focused >= 0 && enabled(focused)) {
                    if (w == VK_UP || w == VK_DOWN || w == VK_LEFT || w == VK_RIGHT) {
                        const double direction = w == VK_UP || w == VK_RIGHT ? 1.0 : -1.0;
                        if (focused == shape) {
                            const int button = clipButton(clipIndex(controller->getParamNormalized(shape)));
                            edit(shape, clipValue(std::clamp(button + static_cast<int>(direction), 0, 2)));
                            return 0;
                        }
                        const double step = stepped(focused) ? 1.0 / choiceSteps(focused) : 0.01;
                        edit(focused, controlValue(focused) + direction * step);
                        return 0;
                    }
                    if (w == VK_HOME) {
                        edit(focused, defaults[focused]);
                        return 0;
                    }
                }
                break;
            case WM_NCDESTROY:
                SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
                window = nullptr;
                break;
        }
        return DefWindowProcW(hwnd, message, w, l);
    }

    int curveHeight() const { return curveVisible ? TransferGraph::height : 0; }
    int logicalHeight() const { return (compact ? compactHeight : height) + curveHeight(); }

    void syncLayout()
    {
        const bool collapse = controller->getParamNormalized(emphasisOn) < 0.5;
        const bool show = controller->getParamNormalized(showCurve) >= 0.5;
        if (compact == collapse && curveVisible == show)
            return;
        curveVisible = show;
        if (draggedBand >= 0 || (dragging >= aType && dragging <= bQ)) {
            endDrag();
            if (GetCapture() == window)
                ReleaseCapture();
        }
        if (collapse && focused >= aType && focused <= bQ)
            focused = emphasisOn;
        compact = collapse;
        ViewRect wanted(0, 0, rect.getWidth(),
                        static_cast<int32>(std::lround(rect.getWidth() * logicalHeight() / double(width))));
        if (plugFrame)
            plugFrame->resizeView(this, &wanted);
        invalidate();
    }

    double verticalScale() const
    {
        RECT area{};
        GetClientRect(window, &area);
        return std::min(std::max(1L, area.bottom) / static_cast<double>(logicalHeight()),
                        std::max(1L, area.right) / static_cast<double>(width));
    }

    int hit(int x, int y) const
    {
        const float px = float(logicalX(x)), py = float(y / verticalScale());
        if (std::hypot(px - powerX, py - powerY) <= 22)
            return bypass;
        if (trackingButton.Contains(px, py))
            return zeroLatency;
        if (curveButton.Contains(px, py))
            return showCurve;
        if (emphasisSwitch.Contains(px, py))
            return emphasisOn;
        if (enabled(oversampling) && py >= trackingButton.Y && py < trackingButton.GetBottom() && px >= osX &&
            px < osX + 3 * osCell)
            return oversampling;
        if (py >= modeRow && py < modeRow + 26 && px >= clipX && px < clipX + 3 * clipCell)
            return shape;
        for (const auto& d : dials)
            if (enabled(d.id) && std::abs(px - d.x) <= d.r + 22 && std::abs(py - d.y) <= d.r + 24)
                return d.id;
        const auto dy = py - curveHeight() - bandRow;
        if (!compact && dy >= -32 && dy <= 34) {
            for (unsigned i = 0; i < bands.size(); i++) {
                if (std::abs(dy) <= 14 && std::abs(px - bandX(i) - 74) <= 50)
                    return bands[i].type;
                if (!enabled(bands[i].gain))
                    continue;
                for (unsigned k = 0; k < 3; k++)
                    if (std::abs(px - bandKnobX(i, k)) < 32)
                        return bandKnobs(i)[k];
            }
        }
        return -1;
    }

    bool enabled(unsigned id) const
    {
        if (id == oversampling)
            return controller->getParamNormalized(zeroLatency) < 0.5;
        if (id == knee)
            return clipButton(clipIndex(controller->getParamNormalized(shape))) == 2;
        if (id >= aType && id <= bQ) {
            if (controller->getParamNormalized(emphasisOn) < 0.5)
                return false;
            const auto ids = bands[id >= bType ? 1 : 0];
            const auto type = bandType(controller->getParamNormalized(ids.type));
            if (id == ids.type)
                return true;
            return type != BandType::off;
        }
        return true;
    }

    static int choiceSteps(unsigned id)
    {
        return id == oversampling ? 2 : id == shape ? 2 : id == aType || id == bType ? 3 : 1;
    }

    void focusNext(bool reverse)
    {
        std::array<unsigned, order.size()> nav{};
        unsigned count = 0;
        for (const auto id : order)
            if (enabled(id))
                nav[count++] = id;
        const auto end = nav.begin() + count;
        const auto it = std::find(nav.begin(), end, focused);
        if (it == end)
            focused = nav[reverse ? count - 1 : 0];
        else
            focused = nav[(static_cast<unsigned>(it - nav.begin()) + (reverse ? count - 1 : 1)) % count];
    }

    void chooseKnee(HWND hwnd)
    {
        HMENU menu = CreatePopupMenu();
        if (!menu)
            return;
        const double value = controlValue(knee);
        for (int percent : {0, 10, 25, 50, 75, 100}) {
            wchar_t name[32];
            swprintf_s(name, L"%d%%%s", percent, percent == 0 ? L"  Hard" : percent == 25 ? L"  Soft" : L"");
            AppendMenuW(menu, MF_STRING | (std::abs(value * 100 - percent) < 0.05 ? MF_CHECKED : 0), percent + 1,
                        name);
        }
        POINT anchor{static_cast<LONG>((dials[3].x - 30) * verticalScale()),
                     static_cast<LONG>((dials[3].y + 25) * verticalScale())};
        ClientToScreen(hwnd, &anchor);
        const auto result =
            TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, anchor.x, anchor.y, 0, hwnd, nullptr);
        DestroyMenu(menu);
        if (result && enabled(knee))
            edit(knee, (result - 1) / 100.0);
    }

    void chooseBandType(HWND hwnd, unsigned id)
    {
        HMENU menu = CreatePopupMenu();
        if (!menu)
            return;
        const auto selected = static_cast<unsigned>(bandType(controller->getParamNormalized(id)));
        for (unsigned i = 0; i < typeNames.size(); ++i)
            AppendMenuW(menu, MF_STRING | (i == selected ? MF_CHECKED : MF_UNCHECKED), i + 1, typeNames[i]);
        POINT cursor{};
        GetCursorPos(&cursor);
        const unsigned result =
            TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, cursor.x, cursor.y, 0, hwnd, nullptr);
        DestroyMenu(menu);
        if (result > 0 && result <= typeNames.size())
            edit(id, (result - 1) / 3.0);
    }

    PointF bandPoint(unsigned index) const
    {
        const auto ids = bands[index];
        const double frequency = controller->getParamNormalized(ids.frequency);
        const double gain = plain(ids.gain, controller->getParamNormalized(ids.gain));
        const bool bell = bandType(controller->getParamNormalized(ids.type)) == BandType::bell;
        return {plotLeft + plotWidth * static_cast<float>(frequency), plotY(bell ? gain : gain * 0.5)};
    }

    int hitBand(double x, double y) const
    {
        int nearest = -1;
        double distance = 13.0;
        for (unsigned i = 0; i < bands.size(); ++i) {
            if (!enabled(bands[i].gain))
                continue;
            const auto p = bandPoint(i);
            const double candidate = std::hypot(x - p.X, y - p.Y);
            if (candidate < distance) {
                nearest = static_cast<int>(i);
                distance = candidate;
            }
        }
        return nearest;
    }

    static float plotY(double db)
    {
        const auto bounded = std::clamp(db, -double(plotRangeDb), double(plotRangeDb));
        return plotTop + plotHeight * static_cast<float>((plotRangeDb - bounded) / (2 * plotRangeDb));
    }

    double logicalX(int x) const { return x / verticalScale(); }

    double controlValue(int id) const
    {
        if (id == knee && clipIndex(controller->getParamNormalized(shape)) == 3)
            return 0.0;
        return controller->getParamNormalized(id);
    }

    void setValue(int id, double n)
    {
        if (id == knee && clipIndex(controller->getParamNormalized(shape)) == 3)
            edit(shape, clipValue(2));
        n = std::clamp(n, 0.0, 1.0);
        controller->setParamNormalized(id, n);
        controller->performEdit(id, n);
        if (id == emphasisOn || id == showCurve)
            syncLayout();
        invalidate();
    }

    void edit(int id, double n)
    {
        controller->beginEdit(id);
        setValue(id, n);
        controller->endEdit(id);
    }

    void beginKnobDrag(HWND hwnd, int id, int y)
    {
        dragging = id;
        lastY = y;
        dragValue = controlValue(id);
        controller->beginEdit(id);
        SetCapture(hwnd);
    }

    void endDrag()
    {
        if (draggedBand >= 0) {
            const auto band = bands[draggedBand];
            controller->endEdit(band.frequency);
            controller->endEdit(band.gain);
            draggedBand = -1;
        }
        if (dragging >= 0) {
            controller->endEdit(dragging);
            dragging = -1;
        }
    }

    void close()
    {
        endDrag();
        if (window) {
            KillTimer(window, 1);
            DestroyWindow(window);
        }
        if (instance) {
            UnregisterClassW(windowClass, instance);
            instance = nullptr;
        }
        background.reset();
        frame.reset();
        if (graphicsToken) {
            GdiplusShutdown(graphicsToken);
            graphicsToken = 0;
        }
    }

    void invalidate()
    {
        dirty = true;
        if (window)
            InvalidateRect(window, nullptr, FALSE);
    }

    void updateClipLight()
    {
        const auto now = GetTickCount64();
        const auto levels = controller->pollMeters();
        if (mono != levels.mono) {
            mono = levels.mono;
            invalidate();
        }
        const bool inChanged = inMeter.update(levels.in, mono, now * 0.001);
        const bool outChanged = outMeter.update(levels.out, mono, now * 0.001);
        const auto next = clipLightFor(levels.reduction);
        const auto old = clipLight;
        if (controller->getParamNormalized(bypass) >= 0.5)
            clipLight = ClipLight::off;
        else if (next >= clipLight || now >= clipLightHeldUntil) {
            clipLight = next;
            clipLightHeldUntil = now + clipLightHoldMs;
        }

        // Limit the window blit to the indicators that actually changed.
        const auto refresh = [&](int x, int y, int right, int bottom) {
            const auto scale = verticalScale();
            RECT region{LONG(x * scale), LONG(y * scale), LONG(std::ceil(right * scale)),
                        LONG(std::ceil(bottom * scale))};
            InvalidateRect(window, &region, FALSE);
        };
        if (clipLight != old)
            refresh(409, 83, 433, 107);
        if (inChanged || outChanged) {
            refresh(730, 82, 850, logicalHeight() - 32);
            if (curveVisible)
                refresh(55, 412, 715, 543);
        }
    }

    float barEnd = 0, panelHeight = 0;
    bool mono = false, dirty = true;
    std::unique_ptr<Bitmap> background, frame;

    bool selected(unsigned id) const { return GetFocus() == window && focused == int(id); }
    void focus(Art a, unsigned id, RectF box)
    {
        if (!selected(id))
            return;
        Pen ring(dim, 1);
        ring.SetDashStyle(DashStyleDot);
        a.g.DrawRectangle(&ring, box.X - 2, box.Y - 2, box.Width + 4, box.Height + 4);
    }
    float pitch() const { return (barEnd - barTop) / 66; }
    static float railX(int stage) { return railMid + (stage ? 36 : -36); }
    void railFace(Art a)
    {
        const float floor = barEnd, step = pitch();
        a.box(730, 80, 120, panelHeight, Color(18, 24, 32), Color(55, 65, 76), 16);
        a.box(733, 83, 114, panelHeight - 6, Color(12, 15, 19), Color(5, 7, 10), 12);
        for (int stage : {0, 1}) {
            const float x = railX(stage);
            a.text(stage ? L"OUT" : L"IN", x - 17, 88, 34, 20, 12, white, true);
            for (int ch = 0; ch < (mono ? 1 : 2); ++ch) {
                const float u = x + (mono ? -6 : ch ? 2 : -14);
                a.text(mono ? L"M" : ch ? L"R" : L"L", u - 2, floor + 3, 16, 16, 10, dim, true);
                for (int i = 0; i < 66; ++i) {
                    SolidBrush off(i < 48 ? Color(43, 26, 27) : i < 60 ? Color(52, 32, 28) : Color(54, 22, 28));
                    a.g.FillRectangle(&off, u, barTop + (65 - i) * step + 1, 12.f, step - 1.55f);
                }
            }
        }
        a.text(L"dBFS", railMid - 20, floor + 28, 40, 20, 10, dim, true);
        for (int db = -60; db <= 6; db += 3) {
            const float y = barTop + (6 - db) * step;
            const bool major = db % 6 == 0;
            const Color ink = db >= 0     ? Color(255, 144, 121)
                              : db >= -12 ? Color(239, 199, 131)
                                          : Color(174, 184, 193);
            for (int sign : {-1, 1})
                a.line(railMid + 20 * sign, y, railMid + (major ? 15 : 18) * sign, y, major ? ink : muted);
            if (major) {
                Str sign = db < 0 ? L"−" : db > 0 ? L"+" : L"";
                a.text(sign + std::to_wstring(std::abs(db)), railMid - 15, y - 9, 30, 18, 11, ink, true);
            }
        }
    }
    void stageMeters(Art a, int stage, const StageDisplay& m)
    {
        const float x = railX(stage), step = pitch();
        auto lamp = [&](float u, float v) {
            if (m.over())
                a.dot(u, v, 5, Color(60, 255, 67, 51), Color(35, 255, 67, 51));
            a.dot(u, v, 2.8f, m.over() ? Color(255, 70, 54) : Color(48, 35, 38),
                  m.over() ? Color(255, 184, 149) : Color(70, 45, 43));
        };

        lamp(x + (stage ? -19 : 19), 98);
        SolidBrush ember(Color(225, 89, 63)), warm(Color(244, 133, 90)), hot(Color(255, 69, 67));
        SolidBrush shine(Color(75, 255, 242, 199));
        auto segments = [](double db) { return int(std::ceil(std::clamp(db + 60., 0., 66.))); };
        for (int ch = 0; ch < (mono ? 1 : 2); ++ch) {
            const auto& p = ch ? m.right : m.left;
            const float u = x + (mono ? -6 : ch ? 2 : -14);
            const int count = segments(p.level);
            for (int i = 0; i < count; ++i) {
                const float top = barTop + (65 - i) * step + 1;
                a.g.FillRectangle(i < 48 ? &ember : i < 60 ? &warm : &hot, u, top, 12.f, step - 1.55f);
                a.g.FillRectangle(&shine, u, top, 12.f, .9f);
            }
            if (p.held > -60 && p.held >= p.level) {
                SolidBrush mark(p.held > 0 ? Color(255, 122, 96) : Color(255, 221, 176));
                a.g.FillRectangle(&mark, u, barTop + (66 - segments(p.held)) * step + 1, 12.f, 2.6f);
            }
        }
    }
    void keyFace(Art a, float x, float y, float w, float h, bool active)
    {
        a.box(x, y, w, h, Color(7, 9, 12), Color(5, 7, 10), 8);
        GraphicsPath face;
        roundedPath(face, x + 1, y + 1, w - 2, h - 2, 6);
        LinearGradientBrush fill(PointF(x, y), PointF(x, y + h), active ? Color(85, 65, 45) : Color(54, 60, 70),
                                 active ? Color(49, 39, 32) : Color(32, 38, 46));
        a.g.FillPath(&fill, &face);
        Pen edge(active ? Color(154, 108, 60) : Color(65, 73, 85));
        a.g.DrawPath(&edge, &face);
        a.line(x + 4, y + 2, x + w - 4, y + 2, active ? Color(144, 102, 61) : Color(88, 94, 101));
        a.line(x + 4, y + h - 2, x + w - 4, y + h - 2, active ? Color(154, 108, 60) : Color(21, 23, 27));
        if (active)
            a.line(x + w * .36f, y + h - 3, x + w * .64f, y + h - 3, Color(231, 163, 88), 1.6f);
    }
    Color keyText(bool active) const { return active ? Color(255, 214, 156) : Color(205, 210, 219); }
    void dial(Art a, float x, float y, float r, int id, Color tint)
    {
        const float angle = float(controlValue(id)) * 270;
        if (selected(id)) {
            Pen ring(dim, 1);
            ring.SetDashStyle(DashStyleDot);
            a.g.DrawEllipse(&ring, x - r - 6, y - r - 6, r * 2 + 12, r * 2 + 12);
        }
        // Each filter's arc grows away from its Off endpoint.
        const bool bipolar = id == inputGain || id == output || id == aGain || id == bGain;
        const float start = bipolar ? 135.f : id == lpFreq ? 270.f : 0.f;
        auto spoke = [&](float deg, float from, float to, Color color, float w) {
            float dx = float(std::cos((135 + deg) * pi / 180)), dy = float(std::sin((135 + deg) * pi / 180));
            a.line(x + from * dx, y + from * dy, x + to * dx, y + to * dy, color, w);
        };
        auto disc = [&](float radius, Color hi, Color lo) {
            LinearGradientBrush b(PointF(x - radius * .4f, y - radius), PointF(x + radius * .4f, y + radius), hi,
                                  lo);
            a.g.FillEllipse(&b, x - radius, y - radius, radius * 2, radius * 2);
        };
        const Color ink(11, 12, 14), ivory(255, 240, 203), porcelain(255, 250, 232);
        auto arc = [&](float f, float from, float to, Color c, float w) {
            Pen p(c, w);
            const float R = f * r;
            p.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
            if (std::abs(to - from) > .1f)
                a.g.DrawArc(&p, RectF(x - R, y - R, R * 2, R * 2), 135.f + from, to - from);
        };
        auto slot = [&](float from, float to, float w, Color c) {
            const float rad = (135 + angle) * float(pi / 180.);
            const float X = cosf(rad) * r, Y = sinf(rad) * r;
            Pen p(c, w);
            a.g.DrawLine(&p, x + from * X, y + from * Y, x + to * X, y + to * Y);
        };
        a.dot(x, y + r * .10f, r * .90f, Color(142, 0, 0, 0), Color(61, 0, 0, 0), r * .11f);
        disc(r * .923f, ink, Color(62, 64, 65));
        disc(r * .895f, Color(9, 9, 11), Color(3, 4, 6));
        disc(r * .838f, Color(93, 95, 98), Color(22, 23, 25));
        disc(r * .808f, Color(49, 51, 55), Color(10, 11, 13));
        disc(.764f * r, Color(113, 115, 117), Color(6, 7, 8));
        disc(.727f * r, Color(55, 57, 59), Color(24, 25, 27));
        arc(.655f, 0.f, 359.94f, fade(ink, 110), .85f);
        arc(.622f, 130.f, 308.f, fade(porcelain, 16), .86f);
        slot(.164f, .855f, .165f * r, ink);
        slot(.19f, .84f, .11f * r, ivory);
        const int ticks = r > 40 ? 12 : 0;
        if (ticks > 1) {
            for (int i = 0; i <= ticks; i++)
                spoke(270.f * i / ticks, r + 1, r + 4, ivory, 1.2f);
        }
        else
            spoke(135, r + 1, r + 3, ivory, 1.1f);
        arc(.98f, 0, 270, Color(69, 74, 79), 1.6f);
        arc(.98f, start, angle, tint, r * .035f + 1.32f);
    }
    void header(Art a)
    {
        for (int i = 0; i < 3; ++i) {
            float y = 28.f + i * 8;
            Pen p(i == 1 ? mint : fade(mint, 175), 3.3f);
            p.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
            a.g.DrawBezier(&p, 21.f, y + 3, 33.f, y - 16, 41.f, y + 14, 55.f, y - 5);
        }
        a.text(L"PeakShifter", 65, 7, 140, 33, 22, white, true, false);
        a.text(L"D U N D A S   D S P", 68, 37, 132, 20, 10, dim, true, false);

        railFace(a);
        const bool zero = displayed[zeroLatency] >= .5;
        const bool off = displayed[bypass] >= .5;
        a.text(L"OVERSAMPLING", 248, 20, 116, 32, 11.5f, zero ? muted : dim, true);
        for (int i = 0; i < 3; i++) {
            float x = osX + osCell * i;
            bool saved = i == int(modeFor(displayed[oversampling])), on = saved && !zero;
            if (zero && saved)
                a.box(x, 20, 50, 32, field, muted, 6);
            else
                keyFace(a, x, 20, 50, 32, on);
            a.text(i == 0   ? L"Off"
                   : i == 1 ? L"2×"
                            : L"4×",
                   x, 20, 50, 32, 13, zero ? (saved ? dim : muted) : keyText(on), true);
        }
        a.box(560, 20, 146, 32, zero ? fade(mint, 30) : panel, zero ? fade(mint, 150) : edge, 8);
        a.dot(578, 36, 4, zero ? mint : field, zero ? mint : muted);
        a.text(L"Zero Latency", 587, 20, 109, 32, 13, zero ? mint : dim, true);
        a.dot(powerX, powerY, 21, panel, edge);
        auto save = a.g.Save();
        a.g.TranslateTransform(powerX, powerY);
        a.g.ScaleTransform(1.45f, 1.45f);
        a.power(0, 0, off ? gold : mint);
        a.g.Restore(save);

        focus(a, oversampling, {osX, 20, 3 * osCell - 4, 32});
        focus(a, zeroLatency, trackingButton);
        focus(a, bypass, {powerX - 21, powerY - 21, 42, 42});
    }
    void module(Art a, float x, float y, float w, float h, Color c)
    {
        a.box(x, y, w, h, panel, edge, 16);
        a.line(x + 12, y, x + w - 12, y, c, 2);
    }
    Str valueText(unsigned id) const
    {
        const double n = controlValue(id), val = plain(id, n);
        switch (id) {
            case threshold:
                return num(val) + L" dBFS";
            case knee:
                if (!enabled(knee))
                    return L"—";
                if (n == 0)
                    return L"Hard";
                [[fallthrough]];
            case bias:
                return num(val) + L"%";
            case aQ:
            case bQ:
                return L"Q " + num(val, 2);
            case hpFreq:
            case lpFreq:
                if (!cutEnabled(id, n))
                    return L"Off";
                [[fallthrough]];
            case aFreq:
            case bFreq:
                return val >= 1000 ? num(val / 1000, 2) + L" kHz" : num(val, 0) + L" Hz";
            default:
                return (val > 0 ? L"+" : L"") + num(val) + L" dB";
        }
    }
    void control(Art a, const Dial& d, Color c)
    {
        auto [id, x, y, r, label] = d;
        if (!enabled(id) || displayed[bypass] >= .5)
            c = muted;
        a.text(label, x - 74, y - r - 28, 148, 20, r > 40 ? 14 : 12.5f, r > 40 ? white : dim, true);
        dial(a, x, y, r, id, c);
        a.text(valueText(id), x - 74, y + r + 5, 148, 20, r > 40 ? 15 : 13, c, true);
    }
    void toggle(Art a, bool emphasis)
    {
        const auto& box = emphasis ? emphasisSwitch : curveButton;
        const float y = box.Y;
        focus(a, emphasis ? emphasisOn : showCurve, box);
        bool active = emphasis ? !compact : curveVisible;
        auto accent = emphasis ? mint : gold;
        a.box(box.X, y, box.Width, box.Height, active ? shade(panel, 1.26f) : panel,
              active ? fade(accent, 185) : edge, 14);
        if (emphasis)
            a.power(588, y + 19, active ? mint : muted);
        else {
            Pen p(active ? accent : dim, 1.6f);
            a.g.DrawBezier(&p, 580.f, y + 25, 592.f, y + 13, 588.f, y + 14, 596.f, y + 14);
        }
        a.text(emphasis ? L"Emphasis" : L"Curve", 603, y + 8, 95, 21, 13.5f, active ? white : dim, true, false);
        float dy = active ? -3 : 3;
        a.line(694, y + 19 - dy * .5f, 699, y + 19 + dy * .5f, dim, 1.4f);
        a.line(699, y + 19 + dy * .5f, 704, y + 19 - dy * .5f, dim, 1.4f);
        a.box(580, y + 34, 128, 24, Color(13, 19, 26), Color(36, 45, 58), 6);
        a.line(585, y + 46, 703, y + 46, edge);

        // Even when collapsed, preview the saved bands, without changing the processor.
        auto saved = displayed;
        saved[emphasisOn] = 1;
        const auto ef = emphasisFilters(displayRate, effectiveMode(saved), saved);
        TransferGraph tf(displayed);
        std::array<PointF, 119> pts;
        for (int i = 0; i <= 118; ++i) {
            const double f = i / 118.;
            double position;
            if (emphasis) {
                const double hz = fromLog(f, 20, 20000);
                const double db = responseDb(ef.sections[0], ef.rate, hz) + responseDb(ef.sections[1], ef.rate, hz);
                position = .5 + db / (2 * plotRangeDb);
            }
            else
                position = (tf.outputDb(-39 + 42 * f) + 39) / 42;
            pts[i] = {585.f + i, y + 56 - float(20 * std::clamp(position, 0., 1.))};
        }
        Pen line(active ? accent : emphasis ? muted : dim, 1.65f);
        a.g.DrawLines(&line, pts.data(), int(pts.size()));
    }
    static constexpr float transferLeft = 64, transferTop = graphTop + 31, transferWidth = 633, transferHeight = 90;
    void transfer(Art a)
    {
        const auto y = graphTop;
        module(a, 16, y, 704, 146, gold);
        a.text(L"Transfer", 30, y + 5, 110, 22, 13, white, true, false);
        TransferGraph graph(displayed);
        if (graph.split()) {
            a.text(L"+  Positive", 132, y + 5, 90, 22, 11.5f, mint, true);
            a.text(L"−  Negative", 225, y + 5, 90, 22, 11.5f, gold, true);
        }
        const float l = transferLeft, t = transferTop, w = transferWidth, h = transferHeight;
        a.box(l, t, w, h, back, edge, 6);
        auto X = [=](double db) { return float(l + w * (db + 39) / 42); };
        auto Y = [=](double db) { return float(t + h * (3 - db) / 42); };
        for (int db = -36; db <= 0; db += 6) {
            auto label = std::to_wstring(db);
            a.line(X(db), t, X(db), t + h, field);
            a.line(l, Y(db), l + w, Y(db), field);
            a.text(label, 20, Y(db) - 8, 40, 16, 10.5, dim);
            a.text(label, X(db) - 18, t + h + 1, 36, 18, 10.5, dim);
        }
        Pen ref(muted, 1);
        ref.SetDashStyle(DashStyleDash);
        a.g.DrawLine(&ref, l, t + h, l + w, t);

        auto state = a.g.Save();
        a.g.SetClip(RectF(l, t, w, h));
        for (bool neg : {true, false}) {
            if (neg && !graph.split())
                continue;
            Pen p(neg ? gold : mint, 2);
            std::array<PointF, 634> path;
            for (size_t i = 0; i < path.size(); i++) {
                const double db = -39 + 42. * i / (path.size() - 1);
                path[i] = {X(db), Y(graph.outputDb(db, neg))};
            }
            a.g.DrawLines(&p, path.data(), int(path.size()));
        }
        a.g.Restore(state);
    }
    void bandsPanel(Art a)
    {
        const float y = graphTop;
        module(a, 16, y, 704, 234, mint);
        float l = plotLeft, t = plotTop, w = plotWidth, h = plotHeight;
        a.box(l, t, w, h, back, edge, 5);
        auto X = [=](double hz) { return float(l + w * toLog(hz, 20, 20000)); };
        auto Y = [](double db) { return float(plotTop + plotHeight * (plotRangeDb - db) / (2 * plotRangeDb)); };
        for (int db = -plotRangeDb; db <= plotRangeDb; db += plotStepDb) {
            a.line(l, Y(db), l + w, Y(db), db ? field : edge);
            if (db % 12 == 0 || abs(db) == 30)
                a.text((db > 0 ? L"+" : L"") + std::to_wstring(db), 20, Y(db) - 8, 40, 16, 10.5f, dim);
        }
        for (int hz : {20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000}) {
            a.line(X(hz), t, X(hz), t + h, field);
            a.text(hz >= 1000 ? std::to_wstring(hz / 1000) + L"k" : std::to_wstring(hz), X(hz) - 19, t + h + 2, 38,
                   16, 10.5f, dim);
        }
        auto ef = emphasisFilters(displayRate, effectiveMode(displayed), displayed);
        auto cuts = cutFilters(displayRate, displayed);
        const bool highPass = cutEnabled(hpFreq, displayed[hpFreq]);
        const bool lowPass = cutEnabled(lpFreq, displayed[lpFreq]);
        std::array<PointF, 501> pre, inv, cut;
        for (size_t i = 0; i < pre.size(); ++i) {
            const double fraction = double(i) / (pre.size() - 1);
            const float x = l + w * float(fraction);
            const double hz = fromLog(fraction, 20, 20000);
            const double db = responseDb(ef.sections[0], ef.rate, hz) + responseDb(ef.sections[1], ef.rate, hz);
            pre[i] = {x, Y(db)};
            inv[i] = {x, Y(-db)};
            const double cutDb = (highPass ? responseDb(cuts[0], displayRate, hz) : 0.0) +
                                 (lowPass ? responseDb(cuts[1], displayRate, hz) : 0.0);
            cut[i] = {x, Y(cutDb)};
        }
        Pen main(mint, 2.1f), mirror(fade(lilac, 200), 1.4f), hp(ice, 1.5f);
        mirror.SetDashStyle(DashStyleDash);
        hp.SetDashStyle(DashStyleDot);
        auto state = a.g.Save();
        a.g.SetClip(RectF(l, t, w, h));
        if (highPass || lowPass)
            a.g.DrawLines(&hp, cut.data(), int(cut.size()));
        a.g.DrawLines(&mirror, inv.data(), int(inv.size()));
        a.g.DrawLines(&main, pre.data(), int(pre.size()));

        a.g.Restore(state);
        for (unsigned i = 0; i < bands.size(); ++i) {
            const auto ids = bands[i];
            const auto type = bandType(displayed[ids.type]);
            const Color tint = i ? lilac : mint;
            const auto letter = i ? L"B" : L"A";
            if (type != BandType::off) {
                const auto pt = bandPoint(i);
                a.dot(pt.X, pt.Y, 10, back, tint, 1.4f);
                a.text(letter, pt.X - 10, pt.Y - 10, 20, 20, 11.5f, tint, true);
            }
            const float x = bandX(i), cy = bandRow;
            a.text(letter, x, cy - 10, 20, 20, 13, tint, true);
            a.box(x + 24, cy - 14, 100, 28, field, edge, 6);
            a.text(Str(typeNames[unsigned(type)]) + L"   ▾", x + 24, cy - 14, 100, 28, 11.5f, white, true);
            focus(a, ids.type, {x + 24, cy - 14, 100, 28});
            for (unsigned k = 0; k < 3; k++) {
                const float cx = bandKnobX(i, k);
                const auto id = bandKnobs(i)[k];
                const auto color = enabled(id) ? tint : muted;
                dial(a, cx, cy - 5, 17, id, color);
                a.text(valueText(id), cx - 32, cy + 14, 64, 20, 11, color, true);
            }
        }
        a.line(368, y + 174, 368, y + 222, edge);
    }
    void paint(Art a)
    {
        header(a);
        module(a, 16, 80, 704, 164, salmon);
        for (float x : {250.f, 486.f})
            a.line(x, 98, x, 226, edge);
        module(a, 16, 254, 320, 146, gold);
        a.text(L"Shape", 32, 265, 68, 26, 14, white, true, false);
        for (int i = 0; i < 3; ++i) {
            float x = clipX + i * clipCell;
            const bool on = i == clipButton(clipIndex(displayed[shape]));
            keyFace(a, x, modeRow, 69, 26, on);
            a.text(i == 0 ? L"Tanh" : i == 1 ? L"Cubic" : L"Knee", x, modeRow, 69, 26, 12, keyText(on), true);
        }
        focus(a, shape, {clipX, modeRow, 3 * clipCell - 3, 26});
        module(a, 346, 254, 212, 146, ice);
        a.text(L"Filters", 360, 265, 130, 26, 14, white, true, false);
        for (const auto& d : dials) {
            const auto color = d.id == bias                        ? lilac
                               : d.id == hpFreq || d.id == lpFreq  ? ice
                               : d.id == threshold || d.id == knee ? salmon
                                                                   : mint;
            control(a, d, color);
        }
        toggle(a, false);
        toggle(a, true);
        if (curveVisible)
            transfer(a);
        if (!compact) {
            const auto saved = a.g.Save();
            a.g.TranslateTransform(0.f, float(curveHeight()));
            bandsPanel(a);
            a.g.Restore(saved);
        }
        a.text(compact ? L"Drag to adjust. Shift for fine tuning. Double-click to reset."
                       : L"Drag a point to adjust frequency and gain. Ctrl + drag for Q. Shift for fine tuning.",
               17, logicalHeight() - 29, 660, 25, 12, dim, false, false);
        a.text(L"PeakShifter", 735, logicalHeight() - 28, 116, 24, 11.5, muted, true);
    }

    void paintLevels(Art a)
    {
        const auto state = displayed[bypass] >= .5 ? ClipLight::off : clipLight;
        const auto light = clipLightColors[unsigned(state)];
        if (state != ClipLight::off)
            a.dot(421, 95, 10, fade(light, 35), fade(light, 30));
        a.dot(421, 95, 5.4f, light, state == ClipLight::off ? edge : fade(light, 155), 1.7f);
        for (int i : {0, 1}) {
            const auto& meter = i ? outMeter : inMeter;
            stageMeters(a, i, meter);
            const double peak = meter.held();
            a.text(peak <= -60 ? L"—" : (peak > 0 ? L"+" : L"") + num(peak), railX(i) - 24, barEnd + 17, 48, 16, 11,
                   meter.over() ? salmon : white, true);
        }
        if (!curveVisible)
            return;
        const auto out = outMeter.level();
        a.text(out > -60 ? L"Live OUT   " + num(out) + L" dBFS" : L"Live OUT   —", 523, graphTop + 5, 204, 22, 12,
               dim, true);
        const TransferGraph graph(displayed);
        for (bool negative : {true, false}) {
            if (negative && !graph.split())
                continue;
            const auto marker = graph.marker(inMeter.level(), negative);
            if (!marker.visible)
                continue;
            // Map the shared transfer graph coordinates to the Windows plot.
            const float x =
                transferLeft + transferWidth * float((marker.px - TransferGraph::left) / TransferGraph::width);
            const float y =
                transferTop + transferHeight * float((marker.py - TransferGraph::top) / TransferGraph::depth);
            a.dot(x, y, 3.4f, marker.outside ? salmon : negative ? gold : mint, back, 1);
        }
    }

    void draw(HDC dc)
    {
        RECT area{};
        GetClientRect(window, &area);
        int w = area.right, h = area.bottom;
        if (w <= 0 || h <= 0)
            return;
        if (!background || background->GetWidth() != UINT(w) || background->GetHeight() != UINT(h)) {
            background.reset(new Bitmap(w, h, PixelFormat32bppRGB));
            frame.reset(new Bitmap(w, h, PixelFormat32bppRGB));
            dirty = true;
        }
        for (unsigned id = 0; id < parameterCount; ++id) {
            const double value = controller->getParamNormalized(id);
            if (displayed[id] != value) {
                displayed[id] = value;
                dirty = true;
            }
        }
        const float scale = float(verticalScale());
        auto prepare = [scale](Graphics& g) {
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
            g.ScaleTransform(scale, scale);
        };
        // Meter ticks reuse the static artwork and frequency responses.
        if (dirty) {
            displayRate = controller->curveSampleRate();
            panelHeight = float(logicalHeight() - 112);
            barEnd = float(logicalHeight() - 84);
            Graphics g(background.get());
            g.Clear(back);
            prepare(g);
            paint({g});
            dirty = false;
        }
        {
            Graphics g(frame.get());
            g.DrawImage(background.get(), 0, 0, w, h);
            prepare(g);
            paintLevels({g});
        }
        Graphics target(dc);
        target.DrawImage(frame.get(), 0, 0, w, h);
    }
    IPtr<Controller> controller;
    bool compact = false, curveVisible = false;
    StageDisplay inMeter, outMeter;
    HMODULE instance = nullptr;
    HWND window = nullptr;
    ULONG_PTR graphicsToken = 0;
    std::array<double, parameterCount> displayed{};
    int focused = -1, dragging = -1, lastY = 0;
    double dragValue = 0.0;
    int draggedBand = -1;
    double grabX = 0.0, grabY = 0.0, grabFrequency = 0.0, grabGain = 0.0;
    double displayRate = 48000.0;
    ClipLight clipLight = ClipLight::off;
    ULONGLONG clipLightHeldUntil = 0;
};

} // namespace

IPlugView* PLUGIN_API Controller::createView(FIDString type)
{
    return type && std::strcmp(type, ViewType::kEditor) == 0 ? new Editor(this) : nullptr;
}

} // namespace peakshifter
