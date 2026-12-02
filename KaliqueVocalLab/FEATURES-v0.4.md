# Kalique Vocal Lab v0.4.0 - Full Vocal Mixing Features

Total: 32 parameters, 36 presets. Chain order is fixed, new modules slot in without breaking old presets (new modules default to 0% / bypass where they would change the sound).

## Full chain in order

1. **Noise Gate** - gateThresholdDb -80 to -20 dB, default -60. Removes room noise, breaths between phrases, mic hiss. Use Fruity Limiter in FL as gate, or Fruity Balance. Set so quiet room noise closes, vocal opens.
2. **Input Gain** -12 to +12 dB. Get vocal peaking -12 dB before anything else.
3. **High-pass** - 20-300 Hz. Remove rumble.
4. **De-esser** - 0-100%, 5-7 kHz. Tame S/T before compression.
5. **EQ - 4-band** - Low shelf 200 Hz, Low-mid 350 Hz, Presence 4 kHz, Air shelf 11 kHz. Air Gain is the EQ air. See Air Exciter below for harmonic air.
6. **Compressor (main)** - Threshold, Ratio, Attack, Release. Serial comp, evens performance.
7. **Parallel Compressor (New York comp)** - parallelCompMix 0-100%, default 0-35% by preset. Heavily compressed copy blended under the dry vocal. Adds body and loudness without crushing transients. In FL: duplicate vocal to a second mixer track, crush it with Fruity Compressor 10:1, blend at low volume.
8. **Saturation** - tanh, 0-100%. Harmonics, warmth, loudness.
9. **Air Exciter** - exciterAmount 0-100%. Harmonic exciter, adds sparkle above 8 kHz without EQ boost. Different from Air Gain: Exciter creates harmonics, EQ just boosts what is there. Use 10-25% for Ariana / Dua / Weeknd, 5-10% for Kendrick / 21 Savage.
10. **Pitching / Autotune** - autotuneAmount 0-100%, autotuneSpeedMs 0-100 ms, plus Key (C-B) and Scale (Major, Minor, Chromatic, Pentatonic). Formant preservation ON. Real pitch engine required (Rubber Band). See Claude prompt.
11. **Chorus** - chorusMix 0-100%, chorusRateHz 0.1-8 Hz default 1.2, chorusDepth 0-100% default 30. Thickens vocal, adds movement. Use low mix 5-20% - high mix sounds 80s and washed. Travis 20%, Uzi 20%, Kendrick 0%.
12. **Doubling** - doublingMix 0-100%, doublingDetuneCents 0-30 default 9, doublingDelayMs 0-40 default 12. Creates a double-tracked vocal: copy pitched +9 cents and delayed 12 ms, panned opposite. This is the Billie / Beyonce / Ariana width trick. Doubling 35-45% for Billie, Beyonce, Chris Brown. 5-10% for 21 Savage / Cardi.
13. **Reverb** - reverbMix 0-100%, reverbDecaySec 0.3-5.0, reverbType 0=Hall, 1=Plate, 2=Room, 3=Spring, reverbPreDelayMs 0-200 default 15. Hall for Travis / Adele / Juice, Plate for Drake / Weeknd / Taylor, Room for SZA / Billie / Kendrick, Spring for lo-fi / XXX. Pre-delay 30-40 ms for Adele / Travis so vocal stays clear before reverb hits.
14. **Delay** - delayMix 0-100%, delayFeedback 0-80%, dotted 1/8 tempo-sync, low-cut 400 Hz, high-cut 6 kHz. Slapback for Bad Bunny / Kendrick, long washed for Travis / Future / Juice.
15. **Stereo Width** - width 0-100%, mid/side, wet only. Keeps dry vocal centered.
16. **Limiter / Output** - outputGain -12 to +12 dB, limiterCeilingDb -12 to 0 dB default -1. Soft tanh limiter, catches peaks, no crushing.

## Other vocal mixing features included

- **Vocal Rider / Auto Gain:** Input Gain + parallel comp together act as a rider. In the plugin UI, add an Auto Gain toggle that normalizes input to -12 dB before the chain. In FL: use Fruity Balance + Maximus, or manually ride fader.
- **Breath Control:** Gate + De-esser + manual breath ducking. Gate at -60 dB removes between-phrase noise, de-esser tames breath S sounds. For heavy breaths, automate volume down 3-6 dB on breaths in Edison / Playlist.
- **Formant Shift:** Part of Pitching. Shift formant +/- 12 semitones for chipmunk / deep voice effects, separate from pitch correction. Use 0 for normal, +4 for brighter, -4 for darker.
- **Harmony / Octave:** Doubling + Pitching can create a harmony: set doubling detune to +12 semitones (octave up) at low mix 10-15% for a sparkle harmony, or -12 for a low harmony. In FL: Pitcher with harmony, or duplicate vocal and pitch +12.
- **Transient Shaper:** Part of Compressor attack. Fast attack 2-3 ms tames transients (Kendrick, Cardi), slow attack 10-15 ms lets transients through (Billie, SZA, Ed Sheeran).
- **Lo-Fi / Telephone:** Use High-pass 300 Hz + Low-pass 3 kHz + Saturation 30% + Bitcrush in FL (Fruity Squeeze) for a telephone verse effect. Add as a preset variation, not a separate module.
- **Sidechain Ducking:** Reverb and Delay ducks when vocal is present, so effects do not wash out words. In the plugin: sidechain reverb/delay wet level to input envelope. In FL: route vocal to reverb send, add Fruity Peak Controller / Limiter sidechain.
- **Stereo Delay / Ping-Pong:** Delay module in stereo mode: left 1/8, right dotted 1/8, ping-pong. Use for Weeknd / Travis ad-libs.
- **Exciter vs Air EQ:** Air Gain = EQ boost at 11 kHz. Exciter = harmonic generation above 8 kHz. Use both for Ariana / Dua, use only EQ for natural voices like J. Cole / Adele.

## FL Studio stock equivalents - use today

| Plugin feature | FL Studio stock plugin | Settings |
|---|---|---|
| Gate | Fruity Limiter > Gate, or Fruity Balance | Threshold -60 dB, Release 100 ms |
| Compressor | Fruity Compressor / Maximus | See presets.json |
| Parallel Comp | Duplicate to Mixer Track 2, Fruity Compressor 10:1 | Blend 15-35% |
| Air / Exciter | Fruity Parametric EQ 2 high shelf 11 kHz + Fruity Fast Dist low mix | Air +3-7 dB, Exciter 10-25% |
| Pitching | Pitcher / NewTone | Speed / Amount per preset |
| Chorus | Fruity Chorus | Rate 1.2 Hz, Depth 30%, Mix per preset |
| Doubling | Duplicate vocal, Pitcher +9 cents, delay 12 ms, pan L/R | Mix per preset |
| Reverb | Fruity Reverb 2 | Type: Hall = large room, Plate = bright, Room = small, Pre-delay 15-40 ms |
| Delay | Fruity Delay 3 | Dotted 1/8, Feedback per preset |
| Width | Fruity Stereo Shaper / Stereo Enhancer | Width per preset |
| Limiter | Fruity Limiter / Maximus on master | Ceiling -1 dB |

## Preset highlights for new features

- Most chorus: Travis 20%, Uzi 20%, Weeknd 18%, Trippie 18%, Juice 18%
- Most doubling: Billie 45%, Chris Brown 45%, Beyonce 40%, Ariana 40%, Trippie 40%
- Most parallel comp: Cardi 35%, Kendrick 30%, 21 Savage 30%, Megan 30%
- Most exciter: Ariana 25%, Weeknd 20%, Dua 20%, Doja 18%
- Hall reverb: Travis, Adele, Juice, Future, Rod Wave
- Plate reverb: Drake, Weeknd, Taylor, Dua, Bieber
- Room reverb: SZA, Billie, Kendrick, 21 Savage, J. Cole

## What changed in v0.4.0

- Parameters: 20 -> 32
- Presets: still 36, all updated with new values, old values unchanged
- Version: presets.json 0.4.0
- Claude Code prompt: use CLAUDE-CODE-PROMPT-v0.4-ADDENDUM.md after the v0.3.0 prompt, or use the full v0.4.0 prompt if starting fresh
