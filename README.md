# PeakShifter by DundasDSP

PeakShifter is a clipper for kick transients and buses. [Download the Windows x64 VST3](https://github.com/raphael-foliveira/PeakShifter/releases/latest). New instances open in compact mode with Emphasis off. Enable Emphasis to shape the signal before clipping and apply the inverse EQ afterward.

![PeakShifter with Zero Latency and Oversampling in the header in compact view](docs/peakshifter-compact.png)

- **Shape** selects Tanh for gradual saturation, Cubic for a smooth transition to a flat ceiling, or Knee for an adjustable quadratic transition. Turn the Knee dial below the selector to adjust the width. Right-click it for presets. At **0%** Knee hard clips. The default **25%** matches the original Soft mode. At **100%** rounding spans zero to twice the threshold amplitude. Tanh and Cubic ignore width. The host retains Hard (legacy) for old automation. Changing its width in the editor switches to Knee.
- **Bias** makes positive peaks saturate earlier, adding even harmonics when driven. It works in every clip mode and defaults to **0%** for symmetric clipping. At 100%, the positive clipping limit is one third of the negative limit in magnitude. A 5 Hz DC blocker acts only on the added distortion. Try 20–30% on a bus and match the output level before comparing.
- **Curve** toggles the transfer graph independently of Emphasis. It starts hidden and remembers your choice per instance. The graph plots input level horizontally and output level vertically in dBFS. The dashed diagonal marks unity. The curve includes Input, the clipper and Output. It excludes EQ, filters and oversampling because those depend on surrounding samples. Bypass shows unity. Both axes span −39 to +3 dBFS. With Bias active, mint shows positive peaks and amber shows negative peaks. The markers predict both responses at the same measured input magnitude, before DC removal. They disappear below range and turn red above it. The graph’s OUT readout follows the actual output meter, which can exceed 0 dBFS after trim or filtering.
- **Zero Latency** sits beside Oversampling in the header. Click it to track with zero added delay. The [button turns mint and the oversampling controls dim](docs/peakshifter-tracking.png). Click again to restore your oversampling setting. Zero Latency also applies during offline rendering.
- **Oversampling** offers Off, 2× and 4×. With Zero Latency disabled, all three settings add 40 samples of delay, even in bypass.
- **Input** adds up to 24 dB of gain or attenuation before filtering and clipping. **Threshold** sets the internal ceiling, and **Output** adjusts the level sent to the next plug-in.
- **IN and OUT** show sample peaks in dBFS after input gain and after output trim. Stereo tracks have separate left and right bars. Mono tracks have one bar per meter. Each readout holds the louder peak for 0.8 seconds. A red light above the meter indicates a held peak above 0 dBFS.
- The indicator beside Threshold stays dark without clipping and briefly holds the strongest color. It progresses from green to yellow at 1 dB, amber at 3 dB, and red at 6 dB of peak reduction inside the clipper.
- **Emphasis** has two draggable ±24 dB bands and an On/Off toggle that keeps their settings. Each band can be a low shelf, bell, or high shelf. Q (0.25–8.00) controls bell width or shelf resonance. Both bands start at Q 0.71. The dashed curve shows the inverse EQ after clipping.
- **Filters** has an input high-pass knob to control how much bass drives the clipper and an output low-pass knob to tame generated highs. Turn High-pass fully down or Low-pass fully up to switch it off. The dotted trace shows the enabled cuts’ combined linear response.

**Allow output headroom.** Oversampling filters the change made by clipping and adds it back to a delayed copy of the signal. This preserves quiet audio in the linear part of the knee, but peaks can exceed Threshold even with Bias, Emphasis and both filters off. Check OUT and lower Output as needed. Use a dedicated limiter downstream if you need a guaranteed ceiling. [Sample peak measurements](docs/sample-peaks.md)

The Emphasis graph shows ±30 dB in 6 dB steps. Overlapping bands can extend beyond the display without changing the actual EQ response. Drag a graph point horizontally for frequency and vertically for gain. Hold Ctrl before dragging vertically to adjust Q alone. Add Shift for fine adjustments. Ctrl+double-click a point to reset Q. Each band also has frequency, gain and Q knobs below the graph.

The power icon at the top right toggles bypass. Mint means active and amber means bypassed. Switch Emphasis off to hide the graph and band controls. The Curve and Emphasis buttons preview the transfer function and saved EQ. The main controls stay in place as the graphs open below them. The Windows editor measures 864 × 432 pixels in compact mode and 864 × 832 with both graphs open. Window resizing depends on host support.

![PeakShifter with Curve and Emphasis expanded](docs/peakshifter-meters.png)

New instances default to Knee at 25% with a −1 dBFS threshold, 4× oversampling, unity input gain and both band gains at 0 dB. For tracking, enable Zero Latency with the transport stopped so the host can update delay compensation. Sessions saved before v0.9.0 with OS Off open in Zero Latency mode. Older 2× sessions use 40 instead of 20 samples of delay, with host compensation.

When upgrading from an earlier name, move the previous bundle out of your DAW’s scan paths before installing. Both versions share the same VST3 IDs.

The Windows VST3 is a folder bundle. Copy the entire `PeakShifter.vst3` folder into `C:\Program Files\Common Files\VST3` and rescan the plug-ins in your DAW.

Version 0.10.1 updates licensing and packaging. Audio processing, controls and saved sessions are unchanged from 0.10.0.

[Download the 0.10.1 corresponding source](https://github.com/raphael-foliveira/PeakShifter/releases/download/v0.10.1/PeakShifter-0.10.1-Corresponding-Source.zip) with the SDK sources needed for the Windows build. See [Building.txt](Building.txt) for build and test commands and [Readme.txt](Readme.txt) for installation and setup.

PeakShifter is distributed under the [GNU AGPL v3](LICENSE) without warranty. See [third-party notices](THIRD-PARTY-NOTICES.txt) for dependency revisions and licenses.

Current releases are Windows-only. macOS VST3 and AU distribution is paused. Earlier Mac previews remain available in the release history.
