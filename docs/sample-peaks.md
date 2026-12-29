# What Threshold controls

[Issue #7](https://github.com/raphael-foliveira/PeakShifter/issues/7) asks whether the clipper can guarantee a maximum sample value before Output trim. **Keep the current sound as the default.** A strict ceiling would need a separate, opt-in process. This study adds no controls or audio processing to the plug-in.

## Why peaks can return

PeakShifter delays the input and adds the filtered difference between the shaped and unshaped signals. With a linear knee region, zero correction leaves an exact delayed copy, even at high frequencies. Near Nyquist the resampling filters can attenuate the correction much more than the delayed input. Even away from Nyquist, removing harmonics that formed a flat top can raise peaks.

The Curve display predicts the static transfer. The light measures reduction in the internal clipper. OUT measures the resulting samples after recombination, filtering, trim and bypass. Only OUT includes all of these effects. None measures intersample peaks.

## Comparison

Windows x64, 48 kHz, sine amplitude 1.5, −1 dBFS Threshold, Knee 25%, unity gains, no Bias, EQ or cuts. Sample peaks in dBFS over one second after a one-second warm-up. The native path gave −1.00 for all three tones. The production columns were cross-checked through the VST3 processor on main and with #4–6 together.

| OS | Hz | Production residual | Full wet | Residual + hard cap | Residual + linked guard |
|---|---:|---:|---:|---:|---:|
| 2× | 997 | −0.99 | −0.99 | −1.00 | −1.00 |
| 2× | 10000 | +0.41 | +0.41 | −1.00 | −1.00 |
| 2× | 20000 | +2.73 | −2.66 | −1.00 | −1.00 |
| 4× | 997 | −0.99 | −0.99 | −1.00 | −1.00 |
| 4× | 10000 | +0.49 | +0.49 | −1.00 | −1.00 |
| 4× | 20000 | +1.43 | −0.29 | −1.00 | −1.00 |

**Full wet** downsamples the entire high-rate signal with the same FIRs. It still overshoots and changes the linear path. A quiet −40 dBFS 20 kHz tone measured −44.76 at 2× and −41.32 at 4×. The residual path stayed at −40.00.

**Hard cap** clips each recombined sample at the host rate. The folded 18 kHz component from 10 kHz changed from −60.67 to −24.46 dBFS at 2× and from −64.68 to −24.54 at 4×. With 100% Bias at 20 kHz and 2×, the absolute mean rose from −140 to −51 dBFS. The existing DC servo operates upstream and cannot correct that added asymmetry.

**Linked guard** multiplies both channels by the gain needed for the larger absolute sample, holds for 2 ms and recovers exponentially with a 50 ms time constant. It needs no lookahead. At 10 kHz the 18 kHz component measured −62.02 and −66.08 dBFS respectively, partly because the entire signal was attenuated. The 2× biased 20 kHz mean was −106 dBFS. These single-bin checks do not rule out other modulation products.

The cost is gain movement that could be audible. After a single sample twice the limit on one channel, both channels were still down 4.82 dB at 10 ms, 1.85 dB at 50 ms and 0.63 dB at 100 ms. That changes the body of a kick and any other material sharing a bus. A below-knee signal nulls from rest but cannot null during recovery.

## If a strict mode is pursued

- Default off for new and restored instances. Keep the old path intact when disabled. A future switch needs state migration and editor tests.
- Link the active channels after de-emphasis, recombination and LPF, before Output trim and the dry crossfade. Use the symmetric Threshold, preserving the internal Bias limits and DC servo. Never guard delayed dry. Positive trim or a partial bypass can exceed the threshold.
- Keep the same reported delay in normal and tracking modes. Test live threshold automation against the aligned wet sample and handle host float rounding before promising a strict bound.
- Show guard attenuation separately from internal clip reduction. Keep Curve static and OUT measured. Evaluate pumping on mixed buses before choosing a release law. A sample ceiling cannot guarantee true peaks.

## Reproduce

From the repository root in an x64 Visual Studio developer prompt, run

```bat
cl /nologo /std:c++17 /O2 /EHsc tools\PeakStudy.cpp /Fe:PeakStudy.exe
PeakStudy.exe > peaks.csv
```

The [offline comparison](../tools/PeakStudy.cpp) prints peak, 18 kHz bin and absolute mean in dBFS with a −300 dB floor. Its separate stress test concatenates 997 Hz, 10 kHz, 20 kHz, a 0.49 × sample-rate burst, a decaying noise hit and silence. The second channel is delayed, inverted and attenuated. It exercises Off/2×/4×, 44.1/48/96/192 kHz, Knee/Cubic/Tanh/legacy Hard, Bias 0/50/100% and two EQ configurations. It also checks the dry impulse delay, delayed bypass, linear impulse integrity and +6 dB trim.

Of 288 stress cases, the left peak exceeded Threshold in 240 residual and 231 full-wet runs. Neither guarded channel exceeded it before trim within 1e−14 linear tolerance. All 288 allowed a higher peak after trim. These deliberately hot synthetic signals do not estimate how often musical material will overshoot.
