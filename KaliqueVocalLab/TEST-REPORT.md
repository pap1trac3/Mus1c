# Kalique Vocal Lab 0.4.0 — test report

Everything below was run on the machine that built the project. Where a check
could not be run, it says so and says why; nothing is marked PASS on the
strength of reading the code.

**Environment**

| | |
|---|---|
| OS | Linux 6.18 (x86-64 cloud container) |
| Compiler | GCC 13.3.0, Release, `-O3`, LTO |
| CMake / generator | 3.28.3 / Ninja |
| JUCE | 7.0.12 |
| Rubber Band | v3.3.0, single-translation-unit build |
| Date | 2 December 2026 |

## Section 10 checklist

| # | Check | Result | Measured |
|---|---|---|---|
| 1 | `Tests/test_presets.py` passes, 36 presets, ranges valid | **PASS** | 17 checks, 0 failed |
| 2 | Release build, no errors, only JUCE warnings | **PASS** | 0 errors, 0 warnings from project sources |
| 3 | Standalone, 1 kHz sine at −12 dB, clean, no clicks, no DC | **PASS** (offline) | −13.2 dBFS out, 1000.5 Hz, DC −100 dBFS |
| 4 | Every preset: no NaN or inf, −30…0 dBFS for a −12 dB input | **PASS** | 36/36 clean, 36/36 in range |
| 5 | 44.1 / 48 / 96 kHz × 64…1024 block, no crash | **PASS** | 15 combinations, all finite |
| 6 | Bypass on and off during playback, no click above −40 dB | **PASS** | click at −95.4 dBFS |
| 7 | Sine 220 → 233 Hz, Amount 100 %, C major, snaps to A or B | **PASS** | held 218.6–222.3 Hz throughout |
| 8 | FL Studio manual test | **NOT TESTED** | no Windows machine and no FL Studio available |
| 9 | CPU under 5 % at 48 kHz / 512 | **FAIL as measured** | 12.4 % with pitch, 6.2 % without — see below |

### Also checked, beyond the brief

| Check | Result | Measured |
|---|---|---|
| Reported latency under 50 ms at 48 kHz | **PASS** | 512 samples, 10.67 ms, constant |
| Bypassed output equals the dry input | **PASS** | −12.00 dBFS out for −12.0 dBFS in |
| Amount 0 leaves an off-scale note alone | **PASS** | 233.1 Hz in, 233.2 Hz out |
| Every continuous control at maximum: finite | **PASS** | no NaN or inf |
| Every continuous control at maximum: ceiling held | **PASS** | −1.00 dBFS against a −1 dB ceiling |
| Standalone launches and the editor draws | **PASS** | run under Xvfb, all three tabs screenshotted |
| Clean configure and build via FetchContent | **PASS** | JUCE and Rubber Band fetched from scratch, built |

**Totals:** `Tests/test_presets.py` 17 / 17. `KaliqueVocalLabVerify` 22 / 22.

## The two results that are not a plain pass

### 9 — CPU

Measured twice, because one number would hide which half to optimise:

| Configuration | Load on one core |
|---|---|
| Full chain, pitch correction off | **6.19 %** |
| Full chain, pitch correction on | **12.36 %** |
| Rubber Band's share | about 6.2 points |

Both figures are the heaviest sensible setting: reverb, delay, chorus,
doubling, parallel compression and the exciter all running at once. Measured
as wall-clock time to render 15 s of audio at 48 kHz / 512 and divided by 15.

This machine is a shared cloud container, not the "modern CPU" the brief
means, and a real workstation core will be some way faster — but the figure
is reported as measured, not adjusted upward by a guess. On the evidence
here, the target is not met and the honest statement is that it needs
re-measuring on Kalique's own machine before anyone claims otherwise.

If it does need to come down, the first thing to try is handing Rubber Band
one channel instead of two when the two input channels are identical, which
a mono vocal track always is. That is roughly a 40 % saving on the dominant
cost and is listed as a v1.1 item rather than done here, because it changes
behaviour when the channels differ and the brief fixed v1's scope.

### 8 — FL Studio

Not tested, and not testable from here: FL Studio is Windows and macOS only
and neither was available. What *was* done instead:

- The Standalone build was launched under a virtual display, the editor drew
  correctly, and all three tabs were screenshotted and checked.
- Every audio check in this report runs against `KaliqueVocalLabProcessor`
  itself — the same class the VST3 wrapper hosts — so the DSP, the preset
  loading, the parameter ranges and the latency reporting are all exercised
  as they will be in a host.
- What remains unverified is the wrapper boundary: VST3 scanning, FL's
  parameter automation, plug-in delay compensation actually being applied,
  and GUI behaviour inside FL's wrapper window.

The first thing to check in FL Studio is **plug-in delay compensation**: the
plug-in reports 512 samples of latency and FL must be compensating for it, or
the vocal will sit 10.7 ms late against the beat.

## Three real bugs the harness found

Recorded because each one would have shipped silently.

1. **The whole plug-in was silent.** `ProcessorDuplicator` hands its one
   coefficient object to each mono filter when it is prepared, so
   `duplicator.state = Coefficients::makeHighPass (...)` replaced the pointer
   the duplicator held while every filter kept using the default-constructed
   object it was given — and a default `Coefficients` has all-zero taps, so
   the high pass output silence rather than audio. Fixed by assigning through
   the pointer, `*state = *make...`, which is what updates the shared object.
   Found by the level check in test 3, bisected by tracing the peak after
   each stage.

2. **The output limiter distorted everywhere.** `ceiling * tanh (x / ceiling)`
   is bounded by the ceiling, but it is not transparent below it: at a −1 dB
   ceiling and a −12 dB signal its third harmonic measured about −31 dBFS, so
   every vocal was being soft-clipped whether or not it was near the ceiling.
   Replaced with a curve that is exactly flat up to a knee 3 dB below the
   ceiling and tanh above it, with matching derivatives at the knee so there
   is no corner. Found because the bypass click test was reading the
   distortion and could not tell it from a click.

3. **The EQ curve read flat at its floor.** The filter coefficients were only
   built in `prepareToPlay`, but a host may open the editor first — and the
   standalone build does exactly that when no audio device opens. The display
   showed every frequency at −36 dB. Fixed twice over: the chain now has
   valid coefficients from construction, and the curve is computed from the
   parameter values on the message thread rather than read off the live
   filters while the audio thread is using them.

A fourth, smaller one: parameter readouts printed `38.0000000 %` because
`AudioParameterFloat` falls back to default double formatting when no string
function is supplied. The formatting now lives on the parameter, so FL
Studio's automation lane reads the same text the knob does.

## How to re-run all of this

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
python3 Tests/test_presets.py
./build/KaliqueVocalLabVerify_artefacts/Release/KaliqueVocalLabVerify
```

Both test programs exit non-zero on failure.
