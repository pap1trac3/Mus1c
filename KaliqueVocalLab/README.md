# Kalique Vocal Lab

A vocal chain plug-in — VST3, AU and Standalone — built around one idea: the
settings that make a modern rap or pop vocal sit in a beat are well known, so
the plug-in should start from one of them and let you fix the three things
that are wrong for your voice.

36 presets, 32 parameters, 16 stages, and real pitch correction.

```
Gate -> Auto Gain -> Input -> High Pass -> De-Esser -> 4-band EQ ->
Compressor -> Parallel Compressor -> Saturation -> Exciter ->
PITCH CORRECTION -> Chorus -> Doubler -> Reverb -> Delay -> Width -> Output
```

- **Version** 0.4.0
- **Formats** VST3, Standalone everywhere; AU additionally on macOS
- **Latency** 512 samples, 10.7 ms at 48 kHz, constant
- **Build** see [BUILD.md](BUILD.md) — two commands, no manual dependencies
- **Test results** see [TEST-REPORT.md](TEST-REPORT.md)

## The pitch correction is real

This is worth saying plainly, because plenty of plug-ins call a chorus with a
dry/wet knob "autotune".

Three separate things happen, and all three are implemented:

1. **Detection.** YIN (de Cheveigné and Kawahara, 2002) finds the fundamental.
   It runs on a 12 kHz decimated copy of the signal behind a 2 kHz anti-alias
   filter, because YIN's difference function costs *window × lag range* — about
   650,000 operations per analysis at 48 kHz against about 60,000 at 12 kHz
   for the same answer, and the filter also stops upper harmonics pulling the
   estimate onto a sub-multiple.
2. **Quantisation.** The detected frequency becomes a MIDI note, the nearest
   note in the chosen key and scale becomes the target, and the difference is
   the correction. **Amount** scales it and **Retune** smooths it in the
   semitone domain: 0 ms is the hard snap, 40 ms glides.
3. **Shifting.** [Rubber Band Library](https://breakfastquay.com/rubberband/)
   v3.3.0 in real-time mode does the actual pitch shift, with formant
   preservation on, so a large correction does not produce a chipmunk.

The verification harness proves it rather than asserting it. Feed a sine
sweeping 220 Hz (A) up to 233 Hz (A♯) with Amount at 100 %, key C major, and
the output holds at **218.6 – 222.3 Hz** across the whole sweep. A♯ is not in
C major, so the correct answer is to stay on A, and that is what comes out.
At Amount 0 the same 233 Hz input comes out at 233.2 Hz, untouched.

### Licence consequence, please read

Rubber Band is **GPLv2-or-later, or a commercial licence** from Particular
Programs Ltd. Linking it makes this plug-in a derived work:

- Building it for yourself and using it on your own records — fine, no
  obligation.
- **Distributing or selling the binary** — you must either release the
  plug-in's source under the GPL, or buy a commercial Rubber Band licence
  first. See <https://breakfastquay.com/rubberband/licensing.html>.

This is the one decision in the project that is not a technical one. It is
flagged here rather than buried because it has to be made before the plug-in
leaves your machine.

## Presets

36 presets, each named after the sound rather than the artist, with the
inspiration shown in brackets in the menu: *Toronto Clean (Drake)*,
*Astro Rage (Travis Scott)*, *After Hours (The Weeknd)*, and so on.

**Artist-inspired. Not affiliated with or endorsed by the artists.** The
footer of the plug-in says the same thing. No artist's audio, samples or
impulse responses are used — every reverb is JUCE's algorithmic one.

`presets.json` is the single source of truth: it carries both the preset
values and the min/max/default of all 32 parameters, and it is compiled into
the binary. Adding a preset is a data change, not a code change.

Your own presets are saved as JSON in
`Documents/Kalique Vocal Lab/Presets/` — found through
`File::getSpecialLocation`, so it resolves on any machine and any user
account.

## The interface

720 × 480, resizable between 620 × 420 and 900 × 600.

- **Top bar** — searchable preset menu, A/B snapshots with a copy button,
  Save, Bypass.
- **Pitch strip** — the detected note, the frequency it is being moved to, and
  a cents-offset bar, next to Amount, Retune and Formant and the key/scale
  menus. A pitch corrector you cannot see working is a pitch corrector you
  cannot trust.
- **Three tabs** — *Main* holds the eight controls touched on every vocal;
  *Space* holds reverb, delay, chorus and doubling; *Dynamics* holds the gate,
  the compressor, parallel compression, the exciter and the ceiling.
- **Meters** — input, gain reduction and output, refreshed at 30 Hz.
- **EQ curve** — drawn from the same coefficient maths the audio goes through.

**Keyboard:** up and down step through presets, space toggles bypass.

## What runs on the audio thread

`processBlock` allocates nothing, locks nothing, opens no file and calls
nothing that can block. Every buffer is sized in `prepareToPlay`. Denormals
are off for the whole call. Every audible parameter is smoothed over 20 ms.

Bypass is a 20 ms crossfade to a *delayed* copy of the input rather than a
branch around the chain. The delay keeps the bypassed signal sample-aligned
with the processed one, so an A/B comparison is honest, and the chain keeps
running underneath, so there is no reverb tail chopped off or compressor
envelope reset waiting to click on the way back in. Measured click on toggle:
**−95.4 dBFS**, against a −40 dBFS budget.

No internet access, no telemetry, no analytics, no licence check.

## Known limitations

- **CPU.** On the cloud container this was built on, one instance costs about
  **12.4 %** of one core at 48 kHz / 512 samples with pitch correction
  running, and **6.2 %** with it off. The brief asked for under 5 % on a
  modern CPU; this machine is a shared virtual one and will be slower than a
  real workstation, but the figure is reported as measured rather than
  adjusted. Rubber Band is about half the cost.
- **AU is not built or validated here.** `juce_add_plugin` adds the AU format
  only on macOS, and this was built on Linux, so AU has never been compiled
  or run through `auval`.
- **FL Studio has not been tested.** No Windows machine and no FL Studio were
  available. Everything in `TEST-REPORT.md` was measured offline against the
  real processor, and the Standalone build was run and screenshotted under a
  virtual display.
- **Spring reverb is an approximation.** JUCE's reverb has no dispersive
  delay line, so Spring is a short bright room with a band-limited feedback
  tap rather than a physical model.
- The doubler and the delay are stereo effects; in a mono-out configuration
  they still work but the ping-pong delay collapses to a single tap.

## Layout

```
CMakeLists.txt          JUCE + Rubber Band + the plug-in and its test harness
presets.json            36 presets and all 32 parameter ranges
Source/
  ParameterIDs.h        every APVTS id, and the JSON-key mapping
  PluginProcessor.*     parameters, state, the orchestrated chain
  PluginEditor.*        the window
  PitchCorrector.*      YIN detection, scale quantisation, Rubber Band
  VocalChain.*          the other fifteen stages
  Presets.*             parsing the embedded JSON, user presets
  UI/                   look and feel, knobs, meters, EQ curve
Tests/
  test_presets.py       presets.json against what the plug-in expects
  Verify.cpp            offline audio checks against the real processor
```
