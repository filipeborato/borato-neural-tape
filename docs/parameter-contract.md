# State Contract (XML v7 / JUCE versionHint 2)

The host receives JUCE parameters with `versionHint` 2. XML state versioning is independent of that hint. Physical ranges are listed below; the host automates normalized values. Audio thread reads use atomic pointers captured at construction. Every target uses a 20 ms linear ramp (in linear gain for the three dB controls).

| ID | Range | Default | Semantics |
|---|---|---|---|
| `inputDb` | -12…+12 dB | 0 | Excitation into the processed path |
| `driveDb` | -12…+12 dB | 0 | Gain before the GRU, inverse gain after transport |
| `bias` | 0…1 | 0.5 | CHOWTape: conditioned response to its Tape Bias, reversed since XML v6 (0 is the teacher's 1). Akai: modelled from published tape curves. Neutral at center |
| `mix` | 0…1 | 0.5 | Linear dry/wet interpolation |
| `outputDb` | -12…+12 dB | 0 | Gain after mixing |
| `wow` | 0…1 | 0 | Measured Akai speed error from 0.2 to 6 Hz. 0.5 is the recorder, 1 is eight times that |
| `flutter` | 0…1 | 0 | Same for 6 to 20 Hz |
| `hiss` | 0…1 | 0 | Independent per-channel uniform white noise, 0.001 to 100% peak |
| `tapeSpeed` | 0 or 1 | 1 | 3.75 or 7.5 IPS crossfaded between two active histories |
| `quality` | STD or HQ | STD | STD: GRU16 at 1×; HQ: GRU32 with 2× oversampling (non-automatable) |
| `bypass` | false or true | false | Inverted Power switch, preserves PDC |

With `mix = 0`, `outputDb` remains active. `bypass` preserves the dry input. In HQ mode, the dry mix branch passes through a matching 2× polyphase IIR filter so `mix < 1` remains phase-aligned without comb filtering.

## Compatibility

Legacy unversioned presets migrate `input`/`output` to `inputDb`/`outputDb`, `drive` from 0…100 to -12…+12 dB, percentages to 0…1, `power` to inverted `bypass`, `speed` to `tapeSpeed`, and `hq` to `quality`. States prior to version 3 reset `bias` to 0.50 to preserve existing mixes; version 3+ restores the saved `bias`. States prior to version 4 migrate `quality` to `STD`; versions 4 and 5 preserve `STD`/`HQ`. Migration preserves control positions without guaranteeing identical timbre to older prototypes. DAW automation lanes bound to old parameter IDs may require re-mapping. Trees from other plugins or future versions are rejected.

Version 7 adds `transportSeed`, the random seed of the tape motion, so renders repeat and instances differ. A duplicated track keeps the seed. It also converts `wow` and `flutter` from the earlier two-sine motion to the same RMS speed error at the saved `tapeSpeed`, as does NT1Preset version 3 for older user presets.

Wow and Flutter move dry and wet together, fade out below a `mix` of 0.1, and add about 4 ms of delay while active. That delay is not reported to the host. With both at 0 the path is exact.

Version 6 reverses `bias` on CHOWTape. States from versions 3 to 5 on that model are converted to 1 - `bias`, and Akai states are unchanged. NT1Preset version 2 does the same for version 1 user presets. Host automation cannot be converted.

Version 5 adds `modelFamily` to the session. It is a per-instance preference outside APVTS and NT1Preset. The processor notifies the host of non-parameter changes. The following combinations are valid.

| modelFamily | STD model | HQ model |
|---|---|---|
| virtual-tape | nt1-chow-gru16-v1 | nt1-chow-gru32-hq-v1 |
| akai-4000d | nt1-akai-gru16-v1 | nt1-akai-gru32-hq-v1 |

The XML also saves backend, device and optional preset name. Through v4 the family defaults to virtual-tape. V5 requires all 11 distinct parameters, finite in-range values, a valid backend/device and a consistent model ID. Invalid input is checked before replacing state. Recurrent state, delay memory and pending work are transient. Restoration before the first audio block selects the requested family immediately. Later changes use the live transition.

Akai uses Scotch at 3.75 IPS and Maxell at 7.5 IPS, so `tapeSpeed` changes tape and speed together. An unsupported host rate preserves the saved family and passes dry audio. On Akai, Bias maps 0…1 to -5…+5 dB of tape bias, so left is brighter, using published curves for Maxell UD50/35. It is modelled, is neutral at 0.5, and is not a measurement of the recorder. Drive applies compensated excitation. Wow, Flutter and Hiss are creative effects shared by both families. No measured Akai transport or noise synthesis is claimed.
