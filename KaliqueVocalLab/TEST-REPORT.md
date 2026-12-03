# Kalique Vocal Lab 0.8.0 — test report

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
| Plug-in version | 0.8.0 (preset library still 0.4.0 — its format did not change) |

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

### Dynamic EQ and analyser (0.5.0)

Each band is measured twice, static and dynamic, and the two are compared.
Measuring the dynamic run against the knob directly would be wrong for the
shelves — a high shelf cornered at 11 kHz has not reached its full gain at
the 13 kHz test tone, and that shortfall belongs to the shelf, not to the
dynamics. The static run cancels it.

Each render is a tone held for six seconds and then stepped 12 dB louder,
which is exactly the excess at which a dynamic band is defined to act in
full. Six seconds of lead-in because the slow envelope has a 1.5 second time
constant; a shorter run would catch it still climbing and read that as the
band acting.

| Check | Result | Measured |
|---|---|---|
| Dynamic 0: the band ignores level | **PASS** | −9.0 dB quiet, −9.0 dB loud, knob −9.0 dB |
| Dynamic cut: quiet passage left alone | **PASS** | −0.2 dB applied against a −9.0 dB knob |
| Dynamic cut: loud passage reaches the knob | **PASS** | −7.6 dB applied, −9.0 dB static |
| Dynamic boost: quiet passage keeps the lift | **PASS** | 6.4 dB applied, 6.5 dB static |
| Dynamic boost: loud passage withdraws the lift | **PASS** | 1.0 dB applied, 6.5 dB static |
| Every Dynamic control defaults to off | **PASS** | all 36 presets sound as they did in 0.4.0 |
| Analyser: a frame reaches the display | **PASS** | one window transformed |
| Analyser: the loudest bin is the tone | **PASS** | 1007.8 Hz for a 1 kHz tone, 23.4 Hz bins |
| Analyser: magnitude is calibrated | **PASS** | −13.7 dB for a −12 dBFS tone |

### Chorus, delay and reverb (0.8.0)

| Check | Result | Measured |
|---|---|---|
| Delay: the default is still a dotted eighth | **PASS** | 18,002 samples against 18,000 exact |
| Delay: divisions land where the grid says | **PASS** | 1/4 24,002 · 1/16 6,002 · 1/8T 8,002 |
| Delay: Free runs off the millisecond control | **PASS** | 9,602 samples for 200 ms |
| Delay: Mono puts both sides on the same tap | **PASS** | left 18,002, right 18,002 |
| Delay: Ping-Pong offsets the left side | **PASS** | left 12,002, right 18,002 |
| Delay: Tone darkens and brightens the repeats | **PASS** | 5 kHz at −22.2 dB dark, −7.9 dB bright |
| Reverb: the low cut takes the bottom off the tail | **PASS** | 150 Hz at −6.5 dB open, −33.5 dB cut |
| Reverb: the high cut takes the top off the tail | **PASS** | 7 kHz at −16.5 dB open, −34.1 dB cut |
| Reverb: Damping shortens the top of the tail | **PASS** | 7 kHz a second in: −24.6 dB against −48.6 dB |
| Reverb: Modulation moves the tail | **PASS** | largest difference −16.7 dBFS |
| Effect Duck pulls the wet down under the vocal | **PASS** | the removed wet measures −23.1 dBFS |
| Chorus: voices and feedback both change the sound | **PASS** | −6.0 dBFS and −6.5 dBFS of difference |
| Every new control at its extreme: finite, inside the ceiling | **PASS** | −7.20 dBFS against −1 dB |

The delay timings are the ones worth reading twice. A single click through an
otherwise transparent chain, tracking mode on so the engine's 512 samples do
not have to be subtracted, ducking off so the echo is not pulled down by the
click that caused it — and every division lands within two samples of where
the grid says it should, that two being the delay line's interpolation.

The ducking check measures the **difference** between two renders rather than
the output level. Ducking only touches the wet, and under a loud dry vocal
the wet is a small part of the total: pulling it down 12 dB moves the sum by
about one. An earlier version of the test asserted on the sum and failed a
working feature. Subtracting the two renders cancels the dry and leaves
exactly the part ducking removed.

Three of these — Damping, Width and Duck — are offsets or defaults chosen so
that leaving them alone reproduces the old behaviour exactly, which is what
keeps the 36 presets intact. The chorus is the exception: see below.

### Low Latency / tracking mode (0.7.1)

| Check | Result | Measured |
|---|---|---|
| Reported latency drops to zero and comes back | **PASS** | 512 → 0 → 512 samples |
| The signal really is undelayed | **PASS** | click in at 2048, out at 2048 |
| Normal mode still delays by the engine's latency | **PASS** | 513 samples |
| Pitch correction is off, as it must be | **PASS** | 233.1 Hz in, 233.2 Hz out (249.7 Hz when corrected) |
| Switching it on does not click | **PASS** | −84.5 dBFS against a −40 dBFS budget |
| CPU while recording | **PASS** | **2.21 %** of a core against 17.23 % |

The click test is the one that matters: a single impulse through an
otherwise transparent chain comes out at the sample it went in at. That is
where the latency actually is, whatever the plug-in reports. Reporting zero
while still delaying would have passed a check on `getLatencySamples` alone.

The correction check is deliberately written to fail if correction still
worked. A build where an off-scale note still got pulled onto the scale in
tracking mode would mean the 512-sample window was still being filled, and
therefore that the latency had not gone anywhere.

### Interface (0.7.0, Minimal Liquid)

Every one of these drives the real components with synthesised pointer
events, so the gestures are exercised rather than assumed. They need a
display to build into; under `xvfb-run` that is enough.

| Check | Result | Measured |
|---|---|---|
| Minimal Liquid is the default interface | **PASS** | liquid view built |
| Orb: dragging up raises autotune | **PASS** | 20 % → 70.0 % over half a sweep |
| Orb: tap toggles autotune and remembers the setting | **PASS** | off at 0 %, back at 70 % |
| Orb: dragging right hardens the retune speed | **PASS** | 60 ms → 35 ms over a quarter sweep |
| Small orbs: drag changes the effect, tap bypasses and restores | **PASS** | all four: reverb, delay, chorus, doubling |
| Morph: halfway is halfway | **PASS** | 12.0 → 25.0 → 38.0 % reverb |
| Morph: backing out restores the original exactly | **PASS** | 12.000 % against 12.000 % |
| Morph: all the way is the target preset | **PASS** | 38.0 % against 38.0 % |
| Details drawer opens, makes room, and closes again | **PASS** | 640 → 908 → 640 px tall |
| Dark mode, Reduce Motion and Classic Mode all take effect | **PASS** | stored in the state tree, view swapped both ways |
| **The interface changes no audio at all** | **PASS** | bit-identical over 40 960 samples |
| Frame: state update only | **PASS** | 0.07 ms of a 16.7 ms budget (0.4 %) |
| Frame: full window repaint | **PASS** | 4.35 ms of a 16.7 ms budget (26 %) |
| Frame: full repaint, Reduce Motion | **PASS** | 3.30 ms of a 16.7 ms budget (20 %) |

The audio check is the one that matters most: two processors fed the same
signal through the same preset, one with an editor open and driven at frame
rate and the other with none, come out sample-for-sample identical. The
interface is a skin, and that is now a measured fact rather than an
intention.

The frame figures were measured with the clock around the interface only.
An earlier version of the test timed the audio rendering inside the same
loop and reported 3.86 ms for a state update that actually costs 0.07 ms —
two thirds of the figure was the 16 ms of audio being rendered per frame.

The full-repaint figure is a deliberate worst case: `createComponentSnapshot`
rasterises all 640 000 pixels every frame, where a host repaints only what
changed. The view marks the header and the voice pill dirty each frame and
the whole window only twelve times a second, which is when the background
blobs have moved somewhere worth seeing.

**Totals:** `Tests/test_presets.py` 17 / 17. `KaliqueVocalLabVerify` 65 / 65.

### One thing that is not backwards compatible

The chorus engine was replaced. `juce::dsp::Chorus` is a single modulated
tap with no voice count and no stereo placement, and neither could be added
from outside it. Presets with chorus up will sound a little fuller than they
did in 0.7.1. Their stored values are untouched and `presets.json` is
unchanged — what changed is the thing those values drive.

This is stated rather than buried because every other change in 0.5.0,
0.7.0 and 0.8.0 was built specifically so the presets would sound identical,
and this one could not be.

## The two results that are not a plain pass

### 9 — CPU

Measured twice, because one number would hide which half to optimise:

| Configuration | Load on one core |
|---|---|
| Full chain, pitch correction off | about **7 %** |
| Full chain, pitch correction on | about **15 %** |
| Tracking mode (Low Latency on) | about **2 %** |
| Plus all four bands dynamic and the analyser running | about **16 %** |
| Rubber Band's share | roughly half the total |

Run-to-run variance on this shared container is a couple of points — one run
put "everything" *below* "pitch only" — so these are quoted as
approximate. Tracking mode is the one figure comfortably inside the brief's
5 % target, and it is the mode you are in when buffer sizes are smallest.
What the variance does establish is that the dynamic EQ and
the analyser together cost less than the noise floor of the measurement:
the detectors are skipped entirely when every Dynamic control is at zero,
and the analyser is switched off whenever no editor is open.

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

## Bugs the harness found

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

4. **Parameter readouts printed `38.0000000 %`**, because
   `AudioParameterFloat` falls back to default formatting when no string
   function is supplied. The formatting now lives on the parameter, so FL
   Studio's automation lane reads the same text the knob does.

5. **`juce::String (value, 0)` does not mean "no decimals".** JUCE reads a
   decimal count of zero as "shortest exact representation", so it prints
   `70` for 70.0 but `70.3124` for a knob dragged off a round number — and
   it printed `+52.5177 cents` across the pitch bar it was covering. Every
   zero-decimal readout now goes through `roundToInt`. The preset values
   happen to be round numbers, which is why the screenshots looked right
   until something was dragged.

6. **The look and feel threw away every font the editor set.** The
   `getLabelFont` override derived a size from the label's height and
   ignored `Label::setFont` entirely, which silently inflated the small
   captions until they truncated to `Low...` and `DYN...`. It now returns
   the label's own font.

7. **The EQ curve built 1 600 filter objects per frame.** `eqMagnitudeDb`
   took one frequency and built all five sets of coefficients to evaluate
   it, and the curve called it 160 times for each of two curves — every
   one of those `makeHighPass` calls allocating a reference-counted object,
   on the message thread, sixty times a second. The filters are now built
   once per curve and evaluated across the whole axis.

8. **The analyser never ran in the new interface.** Only Classic Mode
   switched the spectrum tap on, so the Minimal Liquid EQ drew its curves
   over an empty spectrum. It now switches on with the drawer and off
   again when it closes, which also keeps the saving: no window open, no
   analyser, no cost.

9. **`PitchCorrector::reset()` allocated a buffer.** It built the engine's
   priming silence on the spot, which was harmless while reset was only
   ever called from `prepareToPlay` — and a real-time violation the moment
   tracking mode started calling it from `processBlock` to re-prime the
   engine on the way back in. The buffer is allocated in `prepare` now.
   Found by reading the function before calling it from a new place, not
   by a test.

10. **The latency readout lagged the button by a message-loop tick.** It
    read `getLatencySamples()`, which only updates when the async handler
    runs, so it still said 10.7 ms over a signal that was already running
    flat out. It is derived from the parameter now.

Numbers 4 to 8 and 10 were found by rendering the editor and looking at it,
which is why `KaliqueVocalLabVerify --screenshot <dir>` exists: it drives
the processor and the editor together and writes a PNG, so the interface
can be checked with real audio flowing through it on a machine with no
sound card.

## How to re-run all of this

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
python3 Tests/test_presets.py

# the interface tests build a window, so on a headless box:
xvfb-run ./build/KaliqueVocalLabVerify_artefacts/Release/KaliqueVocalLabVerify

# and, to look at all four interface states with audio running through them
xvfb-run ./build/KaliqueVocalLabVerify_artefacts/Release/KaliqueVocalLabVerify --screenshot shots
```

Both test programs exit non-zero on failure.
