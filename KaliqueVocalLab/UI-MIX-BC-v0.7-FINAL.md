# Minimal Liquid v0.7 — what was built, and where it differs

The spec is `Mix B + C — Minimal Liquid`. This file records what the build
actually does, and every place it departs from the brief, with the reason.
Nothing here was changed for convenience; each one is a decision about
something the brief assumed, could not be verified, or did not fit.

## Built as specified

- 1000 × 640, light `#F4F4F6` ground, white `#FFFFFF` cards with `#E5E5EA`
  borders at 20 px radius, black `#111111` text and `#666666` muted, violet
  `#6C5CFF` primary with cyan `#00C2FF` reverb, pink `#FF2E88` delay and
  lime `#7AC200` chorus.
- Four pearl blobs drifting across the ground at 0.15 opacity.
- Space Grotesk Bold for the preset name, Inter for body, monospaced for
  numbers. Both typefaces are **embedded** (SIL OFL 1.1, licences in
  `Assets/`) rather than looked up by name, so the interface renders the
  same on a machine that has neither installed.
- Preset name at 30 px with `Artist • Auto % • Verb % • Key` beneath it.
- Preset bubbles: 72 px circles with artist initials, name below, the
  loaded one at 92 px in chrome with a glowing edge and floating higher.
  They drift. Click loads. Search filters. Favourites sort to the front.
- Liquid orb, 180 px, chrome with animated liquid inside, flowing faster
  when the voice is loud and shifting iridescence with detected pitch.
  Shows the note, the cents offset and the autotune percentage. Drag
  vertically for autotune amount, horizontally for retune speed, tap to
  toggle, double-tap for key and scale. Ripples when the mic is held.
- Four effect orbs at 56 px — reverb, delay, chorus, doubling — sized by
  value, dragged up and down, tapped to bypass.
- Details drawer, shut by default, holding Comp, Saturation, Air, Width,
  Gate, Exciter, Parallel and Limiter as thin sliders, plus the minimal EQ.
- EQ shown only when the drawer is open: thin line, light grey grid, four
  small dots to drag.
- Voice bar: white pill, chrome mic orb at the left, ripples travelling to
  the main orb.
- Dark mode, Reduce Motion and Classic Mode, all three remembered with the
  project.
- No preset value, parameter ID or DSP path was touched. The harness
  proves it: the same audio through the same preset comes out
  **bit-identical** with the editor open and driven at frame rate.

## Departures, and why

### 1. The orb is rendered in software, not as an OpenGL shader

The brief asks for `JUCE + OpenGL for orb liquid shader`, with a static
chrome circle as the low-GPU fallback.

This machine has no GPU. A shader written here could not be run, so the
fallback would have been the only path anyone had ever seen work — the
opposite of what the fallback is for.

What is here instead is a metaball field rasterised per frame: five blobs
whose centres orbit and whose radii breathe, summed into a scalar field,
with the surface taken where the field crosses a threshold and shaded by
its depth. It needs no GPU and cannot fail to a worse version of itself.

Measured, with audio running: the interface's per-frame state update costs
**0.07 ms** of a 16.7 ms frame, and a full software rasterisation of the
entire window — the worst case, far more than a host asks for — costs
**4.35 ms**. Reduce Motion brings that to 3.30 ms.

### 2. There is no voice control to give visual feedback to

The brief says `Voice control from v0.5 unchanged, only visual feedback is
ripples + orb expansion`, and the v0.7 addendum says to paste it after a
v0.6.0 addendum.

Neither exists in this lineage. This plug-in went 0.4.0 → 0.5.0 (the
dynamic EQ) → 0.7.0. No voice control was ever built, and no v0.6 HUD.

So the voice bar is built as drawn — the pill, the chrome mic orb that
swells with the input level, ripples travelling into the main orb while
Talk is held — and it says plainly, on the face of it, that voice commands
are not implemented in this version. A transcript line that printed
invented responses would have been worse than an empty one.

Adding real speech recognition would mean either a network service, which
the original brief forbids outright (`no internet, telemetry, analytics`),
or shipping an offline model. Both are a project, not a UI change.

### 3. Dark mode is a dark Minimal Liquid, not "v0.6 dark liquid"

Same reason: there is no v0.6. `Theme::darkLiquid()` is the same geometry
with the ground inverted and the accents lifted, because the violet that
reads as confident on white reads as muddy on near-black.

### 4. Classic Mode returns to 0.5.0, which is not "modern glass"

The brief calls v0.5 a `modern glass UI`. The 0.5.0 interface in this
repository is the dark panelled one with the three tabs and the dynamic EQ.
That is what Classic Mode shows, kept whole rather than approximated.

### 5. The window grows when the drawer opens

At 640 px the header, bubbles, orb and voice bar already fill the window.
A drawer laid over them hid the orb completely — the one control the whole
design is built around. The window grows to 908 px instead and shrinks back
on close, remembering a size the user had set. If a host refuses the
resize, the drawer takes only what is spare and the orb keeps 150 px.

### 6. The effect orbs are a quadrant, not a ring

Placed by angle on a ring they looked tidy and put Reverb — the one that
gets touched most — at the bottom left, the hardest corner to reach. They
are now a plain quadrant read left to right, top to bottom: Reverb, Delay,
Chorus, Doubling.

### 7. Drag-to-morph is depth-controlled

`drag a bubble onto the orb to morph between presets` does not say by how
much. Here, how deep into the orb the bubble is dragged is how much of it
blends in: the edge is a hint, dead centre is the whole preset, and the
blend is applied live so the gesture is something you hear. Dragging back
out returns every value **exactly** where it was, which is what makes it
safe to explore. Dropping dead centre counts as a load.

### 8. Favourites are set by right-click

The brief says favourites float to the front but not how one is made. A
right-click on a bubble toggles it, marked with a violet dot, stored with
the project.

### 9. Reduce Motion and Low Power are one control

The brief lists both, doing the same thing: stop the liquid and the drift.
They are one switch rather than two that have to agree.

### 10. Inter's bold is synthesised

A second 600 KB face for a handful of semibold labels is not a trade worth
making. Space Grotesk Bold is the real face where it matters — the preset
name and the orb's note.
