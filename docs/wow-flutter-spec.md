# Wow and Flutter Spec

Status: implemented in 0.2.0. Blind listening is still open. Applies to CHOWTape and Akai 4000D.

## Result

`ML/transport.py` fits 18 moving parts per speed to two of the four recordings and checks them against the other two. The compiled plugin at center knobs is within 2.9 dB of those unseen recordings in every band ([data](../validation/akai-transport.json)). Tones at 1, 10 and 15 kHz swing less than 0.5 dB at Mix 0.1, 0.5 and 1.0, at 44.1, 48 and 96 kHz. With both knobs at 0 and center Bias, output is still identical to 0.1.0. Active motion adds 0.5% of one core per stereo instance at 48 kHz.

The build differs from the proposal in two points. The fixed delay is 4 ms instead of 3, because slow drift needed the room. Mix 0 stays dry, with motion fading in up to Mix 0.1. A neural network was considered and not used, because tape motion is random and does not depend on the audio.

The remaining sections describe the state before the change and the original proposal.

## Problem

Wow and Flutter sound like a chorus, not like a tape machine. `TapeTransport` is two sine waves driving a linearly interpolated delay, and only the wet signal goes through it. These are measurements of the compiled 0.2.0 CPU VST3 at 48 kHz.

| Finding | Evidence |
|---|---|
| **Mix turns the wobble into a comb filter.** The default Mix is 0.5, so moving wet audio is added to still dry audio. | With Wow 0.14 and Flutter 0.06, a 1 kHz tone swings 20.8 dB at Mix 0.5, 3.8 dB at 0.85 and 0.04 dB at 1.0. |
| **Treble pumps.** Linear interpolation loses treble whenever the delay falls between samples. | With the same settings at Mix 1.0, level swings 2.0 dB at 10 kHz and 5.0 dB at 15 kHz. |
| **The motion is periodic.** Wow is one sine, and Flutter is one sine locked to 9 times its rate. | Lines at 0.4 and 3.6 Hz (3.75 IPS) or 0.8 and 7.2 Hz (7.5 IPS), with nothing else. |
| **Every instance moves together.** Phase always starts at zero. | Two instances give identical output. |
| **Speed works backwards.** The slow speed halves the rate but keeps the delay swing. | At full Wow, speed error is 0.35% RMS at 3.75 IPS and 0.69% at 7.5 IPS. The recorder is specified as worse at 3.75 IPS. |
| **The knob itself bends pitch.** Average delay follows depth, up to 2.2 ms. | Read from the code, not measured. |

## What the real machine does

The [dataset](https://zenodo.org/records/8085482) already used for the Akai models has a 100 Hz pulse train beside the audio. Comparing recorded and played pulse times gives the real speed error of an Akai 4000D, for 95 minutes at each speed. The timing noise is about 7 us, which matches the 6.5 us expected from whole-sample pulse positions.

Speed error, percent RMS:

| Band | Akai 3.75 IPS | Akai 7.5 IPS |
|---|---:|---:|
| 0.2-0.5 Hz | 0.016 | 0.009 |
| 0.5-1 Hz | 0.014 | 0.012 |
| 1-2 Hz | 0.021 | 0.017 |
| 2-4 Hz | 0.040 | 0.073 |
| 4-6 Hz | 0.058 | 0.035 |
| 6-10 Hz | 0.060 | 0.078 |
| 10-15 Hz | 0.072 | 0.043 |
| 15-20 Hz | 0.059 | 0.035 |

- The motion is a set of rotating parts plus noise. The strongest lines are near 2.6, 4.6, 7.75, 10.7 and 13.8 Hz at both speeds, with 5.35 Hz only at 3.75 IPS and 9.2 Hz only at 7.5 IPS. Listed lines hold 63% of the 0.2-20 Hz power at 3.75 IPS and 75% at 7.5 IPS.
- Lines are not steady. Most fade by 15-25%, and the 4.6 Hz line fades almost like noise. The 2.6 Hz line more than doubled between two recordings.
- Below 1 Hz, where our Wow lives, there is very little.
- With an approximate IEC weighting, the result is 0.10-0.12% RMS, in line with published Akai 4000 figures of [0.15% and 0.20%](https://gammaelectronics.xyz/audio_05-1974_akai.html), which use another method.

Limits: this is one recorder. Values are what is heard between its record and playback heads, so frequencies tied to the head delay are reinforced or cancelled. Above 20 Hz pulse timing noise is too large, so scrape flutter cannot be taken from this data.

## Proposal

1. **Move the transport after Mix.** Wet and dry then move together and cannot comb. Mix blends saturation only.
2. **Replace the two sines with the measured shape.** Use 8-10 lines per speed with slow random fading and phase drift, plus shaped noise. Wow controls 0.2-6 Hz and Flutter controls 6-20 Hz. Both families use the Akai transport, and the documentation says so.
3. **Calibrate the knobs.** 0 is off, 0.5 is the measured Akai, and 1 is eight times that, a badly worn machine. Depth is `8 * knob^3`.
4. **Use a 16-point windowed-sinc interpolator.** Calculated worst-case loss at 15 kHz is 0.01 dB, against 5.1 dB now.
5. **Keep a fixed center delay while active.** About 3 ms, entered with a short crossfade, so turning a knob does not bend pitch. At zero the path stays bit-exact, as today. This delay is not reported to the host, like the current one.
6. **Give each instance its own random seed.** Save it in the project so renders repeat. A duplicated track keeps the seed, which suits split stereo pairs.
7. **Convert old values.** XML v7 and preset v3 map Wow and Flutter to the same RMS speed error for the saved IPS. Depth is kept, but character changes on purpose. Host automation cannot be converted.

A Python prototype of item 2 already matches the measured bands within 2.3 dB from 2 to 20 Hz. It is 4-15 dB too quiet below 2 Hz, so its noise shape still needs a fix there.

Embedding the measured trace was rejected. It would loop, and its timing noise would become grain at high depth.

## Out of scope

Scrape flutter, tape stop, dropouts, separate left and right motion, extra rate knobs, and linking the motion of several instances.

## Acceptance

- At 0.5, each band in the table is within 3 dB of the Akai at both speeds.
- With both knobs at 0.5, a tone at any Mix value swings less than 0.5 dB up to 15 kHz, at 44.1, 48 and 96 kHz.
- With both knobs at 0, output is bit-identical to the current build.
- Two instances differ. Reloading a project renders identical audio.
- Moving a knob or automating depth causes no click and no lasting pitch shift.
- The delay never leaves its buffer in a ten-minute simulation at full depth.
- Added cost is below 2% of one core per stereo instance at 48 kHz. No allocation or locks on the audio thread.
- Blind listening on sustained piano, voice and a full mix compares old, new and real Akai motion applied to the same audio. The user approves the result before merge.

## Decision made

With the transport after Mix, Wow and Flutter also move the signal at Mix 0. The alternative keeps Mix 0 fully dry by fading depth out below Mix 0.1. The fade was chosen, because Mix 0 passes dry audio today.
