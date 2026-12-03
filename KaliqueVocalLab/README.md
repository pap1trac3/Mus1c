# Kalique Vocal Lab

A vocal chain plug-in — VST3, AU and Standalone — built around one idea: the
settings that make a modern rap or pop vocal sit in a beat are well known, so
the plug-in should start from one of them and let you fix the three things
that are wrong for your voice.

36 presets, 32 parameters, 16 stages, real pitch correction, a four-band EQ
you can drag — with each band able to follow the signal instead of sitting at
a fixed gain — a tempo-synced delay, a multi-voice chorus, a modulated reverb,
and an interface built around one chrome orb.

```
Gate -> Auto Gain -> Input -> High Pass -> De-Esser -> 4-band EQ ->
Compressor -> Parallel Compressor -> Saturation -> Exciter ->
PITCH CORRECTION -> Chorus -> Doubler -> Reverb -> Delay -> Width -> Output
```

- **Version** 0.7.0
- **Formats** VST3, Standalone everywhere; AU additionally on macOS
- **Latency** 512 samples, 10.7 ms at 48 kHz, constant — or **zero** in
  tracking mode
- **Interface** Minimal Liquid by default, Classic Mode a click away — see
  [UI-MIX-BC-v0.7-FINAL.md](UI-MIX-BC-v0.7-FINAL.md)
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

## Low Latency, for tracking

10.7 ms is what Rubber Band needs to see before it can shift anything, and
it is also what a singer hears as a slap behind their own voice in the
headphones. Plug-in delay compensation does not help them: it aligns the
recorded track with the session, long after the take is over.

The **Low Latency** button in the top bar drops the plug-in to zero. The
figure beside it is what the plug-in is reporting, so you can see which you
are in at a glance, and the orb reads `TRACKING` instead of `AUTO 90%`.

It is a trade, not a free win, and the plug-in says so rather than hiding
it: **pitch correction is off while Low Latency is on.** There is no way to
shift pitch without a window of audio to shift. Everything else — gate, EQ,
compression, saturation, exciter, reverb, delay, doubler, limiter — keeps
running, because none of it adds any latency at all. Pitch *detection* also
keeps running, since it only looks at samples that have already gone past,
so the orb still shows the singer what note they are on.

Measured:

| | Normal | Low Latency |
|---|---|---|
| Reported latency | 512 samples (10.7 ms) | **0** |
| Where a click comes out | 513 samples late | **exactly on time** |
| A 233 Hz note, Amount 100, key C | corrected to 249.7 Hz | 233.2 Hz, untouched |
| CPU, one instance at 48 kHz / 512 | 17.2 % of a core | **2.2 %** |

That last row is the part worth knowing: Rubber Band is roughly half this
plug-in's cost, and switching it off takes one instance from 17 % of a core
to 2 %. Tracking is exactly when you are running the smallest buffer you
can get away with, so the headroom lands where it is needed.

Switching it crossfades over 20 ms, so it does not click — measured at
−84.5 dBFS against a −40 dBFS budget. **Set it between takes rather than
during one**, though: changing reported latency makes the host rebuild its
delay compensation, and that is its own small interruption. For the same
reason the parameter is marked non-automatable.

## Chorus, delay and reverb in detail

The three time effects each had a mix knob and a couple of settings. They now
have the controls you would reach for on a vocal. **Every one of them defaults
to exactly what the effect did before, so all 36 factory presets are
unchanged**, and like the dynamic EQ they are not preset parameters —
`presets.json` is untouched.

In Minimal Liquid they live on the Details drawer's second page; in Classic
Mode they are the **FX** tab.

### Chorus

`juce::dsp::Chorus` is one modulated tap with no way to add voices or place
them, so it was replaced with a chorus that has both. Voices are taps on one
delay line with their LFO phase offset by an equal share of a cycle, so they
never line up and the result is a steady thickness rather than a pulse.

| | |
|---|---|
| **Voices** | 2, 3 or 4. More is thicker. |
| **Feedback** | 0–95 %. Past about 60 % it starts to flange. |
| **Spread** | How far apart the voices sit. At 0 they are all centred and it sums to mono cleanly. |
| **Low Cut** | Keeps the chorus off the bottom of the voice. The filter is on the wet only, so it thickens without thinning. |

**This one does change how presets sound.** It is a different engine, and
presets with chorus up — Astro Rage at 20 %, among others — will be a little
fuller than they were. Their stored values are untouched; the thing those
values drive is better.

### Delay

| | |
|---|---|
| **Division** | 1/4, 1/4T, 1/8 dotted, 1/8, 1/8T, 1/16, or Free. Was fixed at a dotted eighth, which is still the default. |
| **Time** | 10–2000 ms, used when Division is Free. |
| **Routing** | Auto, Mono or Ping-Pong. Auto follows Width, which is how it always behaved. |
| **Tone** | One knob tilts both band limits in opposite directions. Left is a telephone in the next room, right keeps the air on the repeats. |
| **Wobble** | Tape flutter, from two slow sines well off each other's harmonics so it never settles into a pitch of its own. |
| **Drive** | Saturation **inside** the feedback loop, so each pass is dirtier than the last rather than the delay being distorted once on the way in. |

Verified against the grid at 120 BPM: a dotted eighth lands at 18,002 samples
where 18,000 is exact, a quarter at 24,002, a sixteenth at 6,002, an eighth
triplet at 8,002, and Free at 200 ms lands at 9,602.

### Reverb

| | |
|---|---|
| **Damping** | −100…+100, an **offset** from what the room type chose, so a plate stays brighter than a hall at the same setting. |
| **Width** | Same, for the tail's stereo spread. |
| **Low Cut** | 20–1000 Hz on the wet. Was fixed at 300. |
| **High Cut** | 2–20 kHz. The quickest way to push a room further away. |
| **Mod** | Detunes the reverb's input a fraction of a millisecond back and forth, so each reflection lands slightly against the last and the tail breathes instead of sitting still. |

### Shared

**Duck** sets how far reverb and delay step aside while the vocal is actually
singing. It was fixed at 3 dB; the default of 25 % is that same 3 dB, and the
range runs to 12.

## The EQ is dynamic

Each of the four bands has a **Dynamic** control under the curve. At 0 the
band is the fixed filter it has always been. Turn it up and the band starts
listening to itself.

What "listening" means, precisely: a detector shaped like the band itself
(a low pass under the Low shelf, a band pass under each peak, a high pass
over the Air shelf) runs a fast envelope and a slow one, and the band reacts
to how far the fast one is above the slow one. The slow envelope tracks the
fast one rather than the raw signal, so on a steady note the two agree
exactly and the band does nothing. Twelve decibels above its own recent
average is where a band acts in full.

The threshold is therefore **relative, and there is no threshold control**.
That is deliberate. A vocal has perhaps 25 dB less energy at 11 kHz than at
200 Hz, so any shared absolute threshold would have left the Air band dead
and needed per-band calibration — four more knobs to set before anything
happened. Relative means one control per band, working the same way on all
four, at any input level.

One rule covers cuts and boosts, because both mean the same thing — let the
band act on the loud moments and leave the rest alone:

- A **cut deepens** as the band gets loud. A −6 dB Low Mid at Dynamic 100
  does nothing on a quiet line and takes out the full 6 dB when the vocal
  goes boxy.
- A **boost withdraws** as the band gets loud. A +4 dB Air lift stays up on
  a soft phrase and backs off on a harsh one, so it stops feeding sibilance.

Measured, from the test harness: a −9 dB Low Mid at Dynamic 100 applies
**−0.2 dB** through a quiet passage and **−7.6 dB** when the band jumps
12 dB, against **−9.0 dB** for the same band held static. A +9 dB Air shelf
applies **6.4 dB** quiet and **1.0 dB** loud, against 6.5 dB static.

All four Dynamic controls default to 0 and are **not** preset parameters, so
every one of the 36 factory presets sounds exactly as it did in 0.4.0.
`presets.json` is untouched.

### The display

The EQ panel shows three things on one log-frequency axis:

- An **analyser** of the signal as it leaves the EQ — so it shows what the
  curve has just done, not what the compressor and reverb did afterwards. It
  falls at 24 dB per second. It only runs while a window is open; with the
  editor closed it costs nothing.
- The **curve**, drawn twice when any band is dynamic: a dashed ghost for
  what the knobs say and a solid line for what the EQ is applying this
  instant. When nothing is dynamic the two are identical and only one is
  drawn, so a second line never appears without meaning something.
- Four **handles** you drag to set the band gains, with proper begin and end
  gestures so a host records the move as one automation pass rather than a
  scatter of values. Double-click a handle for flat. When a band is dynamic
  a ring fills around its handle as the detector finds energy — that is the
  part that tells you the band is about to move.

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

**Minimal Liquid**, 1000 × 640, resizable 820 × 580 to 1500 × 1100.

A near-white ground with pearl blobs drifting across it. The preset name set
large, the artist and the three numbers that matter under it. Everything that
is not needed right now is somewhere else.

- **Preset bubbles.** Each preset is a circle with the artist's initials, the
  name beneath. They drift. The loaded one is larger, chrome, and floats
  higher. Click to load. Type in the search box to filter. Right-click to
  favourite, and favourites sort to the front.
- **The liquid orb**, 180 px, is the autotune control *and* the pitch
  display. Drag up and down for Amount, left and right for Retune speed.
  Click to toggle — it remembers where it was. Double-click for key and
  scale. It shows the detected note, the cents offset and the amount, flows
  faster when the voice is loud, and shifts iridescence with the pitch.
- **Four effect orbs** ring it — Reverb, Delay, Chorus, Doubling. The orb's
  size *is* the value, which is the whole reason they are orbs: four sizes
  can be compared at a glance in a way four slider positions cannot. Drag up
  for more, click to bypass and click again to bring it back.
- **Drag a bubble onto the orb to morph.** How deep into the orb you drag is
  how much of that preset blends in, applied live so you hear it. Drag back
  out and every value returns exactly where it was.
- **The Details drawer** holds Comp, Saturation, Air, Width, Gate, Exciter,
  Parallel and Limiter as thin sliders, plus the EQ. Shut by default, with
  the four main values summarised on the bar beside the button. Opening it
  makes the window taller rather than covering the orb.
- **Settings** has Dark mode, Reduce Motion and Classic Mode. All three are
  saved with the project.

**Classic Mode** is the 0.5.0 interface, kept whole: three tabs, every
control visible at once, meters, and the same dynamic EQ. Denser, and some
sessions want that.

### The voice bar

The pill at the bottom is built — chrome mic orb that swells with the input
level, ripples travelling into the main orb while Talk is held — but **there
is no speech recognition in this build**, and the bar says so on its face.
The v0.7 brief assumed voice control already existed from a v0.5 that this
plug-in never had. Adding it would mean a network service, which the
original brief rules out, or shipping an offline model. See
[UI-MIX-BC-v0.7-FINAL.md](UI-MIX-BC-v0.7-FINAL.md).

### Typefaces

Space Grotesk Bold and Inter are **embedded in the binary** rather than
looked up by name — a plug-in cannot rely on a font being installed on
someone else's machine, and a silent fallback to the system sans would
quietly undo the design. Both are SIL OFL 1.1 and their licences ship in
`Assets/`.

### Rendering

The orb is a metaball field rasterised in software, not an OpenGL shader.
The brief asked for a shader with a static circle as the low-GPU fallback;
this machine has no GPU, so a shader written here could not have been run
and the fallback would have been the only path ever tested. Measured with
audio flowing: the per-frame state update costs **0.07 ms** of a 16.7 ms
frame, and a full software repaint of the entire window — more than a host
ever asks for — costs **4.35 ms**. Reduce Motion brings that to 3.30 ms.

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

- **CPU.** On the cloud container this was built on, one instance costs
  roughly **16 %** of one core at 48 kHz / 512 samples with pitch correction
  running and about **8 %** with it off. The brief asked for under 5 % on a
  modern CPU; this machine is a shared virtual one and run-to-run variance
  is a couple of points, but the figures are reported as measured rather
  than adjusted. Rubber Band is about half the cost. The dynamic EQ and the
  analyser together come in below that variance — with all four bands
  dynamic and the display open, the difference is not measurable here.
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
- **No voice control.** The bar is there and the ripples are real; the
  speech engine is not. See above.
- **The orb is software-rendered**, not an OpenGL shader. See above.
- **The EQ band frequencies are fixed** at 200, 350, 4000 and 11000 Hz.
  Handles drag vertically only. Movable frequencies would change what a
  preset means, and the 36 presets were authored against these four.

## Layout

```
CMakeLists.txt          JUCE + Rubber Band + the plug-in and its test harness
presets.json            36 presets and all 32 parameter ranges
Source/
  ParameterIDs.h        every APVTS id, and the JSON-key mapping
  PluginProcessor.*     parameters, state, the orchestrated chain
  PluginEditor.*        the window
  PitchCorrector.*      YIN detection, scale quantisation, Rubber Band
  VocalChain.*          the other fifteen stages, and the dynamic EQ
  SpectrumTap.h         the analyser's lock-free window onto the audio
  Presets.*             parsing the embedded JSON, user presets
  UI/                   look and feel, knobs, meters, the EQ display
Tests/
  test_presets.py       presets.json against what the plug-in expects
  Verify.cpp            offline audio checks against the real processor
```
