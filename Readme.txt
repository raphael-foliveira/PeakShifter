PeakShifter 0.10.1 by DundasDSP
Windows x64 VST3 audio effect

This maintenance release updates licensing and packaging. Processing,
controls, presets and project recall are unchanged from 0.10.0.

PeakShifter is distributed under GNU AGPL v3 without warranty. See LICENSE
and THIRD-PARTY-NOTICES.txt. Building.txt explains how to build and test it.
Download the corresponding source including the SDK build inputs at
https://github.com/raphael-foliveira/PeakShifter/releases/download/v0.10.1/PeakShifter-0.10.1-Corresponding-Source.zip

INSTALL

Extract the ZIP. Copy the entire "PeakShifter.vst3" folder into
C:\Program Files\Common Files\VST3 and rescan plug-ins in your DAW.
The system folder may require administrator approval. If your DAW scans
per-user VST3 plug-ins, you can use %LOCALAPPDATA%\Programs\Common\VST3.

Insert PeakShifter on a kick track or kick-only bus so you can shape the
attack independently of the rest of the kit. If your drum instrument uses
multiple outputs, route the kick to a dedicated return in your DAW and
insert PeakShifter there.

FIRST PASS

1. Loop a few hits, including quieter and louder velocities.
2. Turn Emphasis on and drag Band B slightly upward for a 3.50 kHz high shelf.
3. Lower Threshold from -1 dBFS until the sharp edge backs off. If the low
   end starts losing weight, raise Threshold and try a little more Emphasis.
4. Drag Band B left or right to find which part of the attack needs softening.
5. Level-match with Output and compare using Bypass.

CONTROLS

Input          -24 to +24 dB before the high-pass, emphasis and clipping.
                Starts at 0 dB. Raise Input to drive a fixed threshold.

Threshold      -36 to 0 dBFS. Internal clip level. The default knee begins
                about 2.5 dB below it. Even with Bias, EQ and cuts off,
                oversampling can produce higher sample peaks. Check OUT
                and leave headroom. Use a downstream limiter if you
                need a guaranteed ceiling.
Output         -12 to +12 dB. Level trim after processing.
Bypass          Click the power icon at the top right. Mint means active.
                Amber means the latency-matched dry signal is playing.
Shape           Tanh rounds peaks most gradually. Cubic reaches a flat
                ceiling. Knee sets the width of the rounded transition.
                0% hard clips, 25% matches the original Soft default,
                and 100% rounds from zero to twice the threshold.
                Turn the Knee dial or right-click it for presets.
                Tanh and Cubic ignore knee width.
                Set both band gains to 0 dB for conventional broadband clipping.
Bias            0-100% in all clip modes. Raise it to saturate positive
                peaks earlier and add even harmonics. At 0% both sides
                are identical. DC filtering affects only added distortion.
Curve           Toggle the transfer graph. The display setting is saved
                per instance and starts off. Horizontal input and vertical output levels in dBFS.
                The dashed line marks unity. The plot includes Input,
                clipping and Output. It excludes EQ and resampling.
                Both axes span -39 to +3 dBFS. With Bias, mint shows the
                positive half and amber shows the negative half. Dots
                predict the response at the same input peak magnitude.
                OUT shows the measured level, which can exceed 0 dBFS.
Oversampling    Off, 2x, or 4x. Normal mode always adds 40 samples.
Zero Latency    Find this button beside Oversampling. It disables
                oversampling and all added delay for tracking, including
                in bypass and offline renders.
                The selected OS is restored when the switch is off.
                Toggle with playback stopped for host delay compensation.
                Pre-0.9.0 OS Off sessions open with Zero Latency enabled.

Drag knobs vertically. Shift slows dragging or scrolling. Double-click
a knob to reset it. Arrow keys adjust the selected control.

IN and OUT show separate left and right sample peaks in dBFS on stereo
tracks and a single bar per meter on mono tracks. IN follows
Input gain before the high-pass. OUT follows the final output trim.
The bars span -60 to +6 dBFS. Numbers hold the louder peak for
0.8 seconds. Red lights above the meters indicate peaks above 0 dBFS.
In bypass, both meters follow the unprocessed signal.

The indicator beside Threshold is dark when the clipper is idle.
It holds briefly on short hits and progresses from green to yellow at 1 dB,
amber at 3 dB, and red at 6 dB of peak reduction inside the clipper on either channel.

TWO-BAND EMPHASIS

New instances open with Emphasis off. Toggle it to compare with broadband clipping while
keeping both bands' settings and the high-pass and low-pass filters.
Off collapses the graph and band controls. Turn Emphasis back on to
restore them. Window resizing depends on the host.

Band A defaults to a low shelf at 250 Hz and band B to a high shelf at
3.50 kHz. Both start at 0 dB. Each band can be Off, Low Shelf, Bell,
or High Shelf, with ±24 dB gain and a range of 20 Hz to 20 kHz.
Q (0.25 to 8.00) sets bell width or shelf resonance. Shelves start at
Q 0.71 (rounded). Lower Q gives a gentler transition. Higher Q adds a
peak and dip around the shelf frequency. Switching types keeps the Q.

Drag A or B horizontally for frequency and vertically for gain. Shift
slows the move, and double-clicking a point resets that band's gain to
0 dB. Hold Ctrl (Control on Mac) before dragging a graph point up to
raise Q or down to lower it. Ctrl+double-click resets Q. The knobs
beneath the graph adjust frequency, gain and Q for each band.
The solid line shows the pre-emphasis EQ. The dashed shadow is the
matching inverse after clipping. These are filter curves, so they stay
fixed as input level changes.

FILTERS

HP is an optional 12 dB/octave high-pass before emphasis and clipping.
This reduces how much low end drives the clipper. LP is an optional
12 dB/octave low-pass after clipping and de-emphasis, where it can
attenuate highs generated by clipping. Drag or scroll the cutoff knobs.
Turn High-pass fully down or Low-pass fully up to switch it off. Double-click
either knob to reset it to Off. The dotted trace shows their combined linear
response. Bypass skips both cuts.

PeakShifter supports mono and stereo. At unity Output with the cuts
off, the signal stays flat below the knee apart from oversampling delay.
