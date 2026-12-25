# Change log

## 0.2.0 local evaluation

- Select CHOWTape or Akai 4000D from the upper display. XML v7 retains the model independently per instance. Older sessions open on CHOWTape.
- Added 12 Akai packs for STD and HQ: Maxell at 7.5 IPS and Scotch at 3.75 IPS. The existing 12 CHOWTape packs and all 11 host parameters are unchanged.
- Added a 256-frame warm-up and a 20 ms linear model transition. Unsupported host rates pass dry.
- The GPU button now takes the neural models off the CPU, for both tapes. With eight stereo instances at 48 kHz the audio thread needs 92% less time in STD and 97% less in HQ. The CPU takes over any late batch without a gap. See [measurements](docs/gpu-backends.md#cpu-against-gpu).
- Bias works on Akai as a modelled effect based on published Maxell UD50/35 curves. Left is brighter and dirtier, right is darker. Center keeps the captured sound.
- Added dataset checks, pack metadata and paired studies. Both studies also check the treble against the captured response, because waveform error barely sees it. Independent source verification, human listening and distribution review remain open.

- **Changed:** the CHOWTape Bias knob is reversed, so left is brighter on both models. Sessions and user presets saved with 0.1.0 are converted and keep their sound. Factory presets were mirrored. Bias automation written for 0.1.0 is not converted and must be mirrored by hand.
- Rebuilt Wow and Flutter from the measured speed error of a real Akai 4000D, for both models. Center is the measured recorder and full right is eight times that.
- Fixed Wow and Flutter sounding like a chorus. Dry and wet now move together, so Mix no longer creates a comb filter, and the treble no longer pumps.
- **Changed:** Wow and Flutter knobs have a new scale. Sessions, user presets and factory presets keep the same amount of speed error, but the character is different. Automation recorded in the host is not converted. Each instance now moves on its own.

## 0.1.0

Introduced the preset system, validation harness and 2x HQ mode.
