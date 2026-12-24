# State Contract (XML v4 / JUCE versionHint 2)

The host receives JUCE parameters with `versionHint` 2. XML state versioning is independent of that hint. Physical ranges are listed below; the host automates normalized values. Audio thread reads use atomic pointers captured at construction. Every target uses a 20 ms linear ramp (in linear gain for the three dB controls).

| ID | Range | Default | Semantics |
|---|---|---|---|
| `inputDb` | -12…+12 dB | 0 | Excitation into the processed path |
| `driveDb` | -12…+12 dB | 0 | Gain before the GRU, inverse gain after transport |
| `bias` | 0…1 | 0.5 | Conditioned response to CHOWTape Tape Bias, neutral at center |
| `mix` | 0…1 | 0.5 | Linear dry/wet interpolation |
| `outputDb` | -12…+12 dB | 0 | Gain after mixing |
| `wow` | 0…1 | 0 | Up to 4 ms delay swing, 0.4 or 0.8 Hz rate |
| `flutter` | 0…1 | 0 | Up to 0.4 ms delay swing, 9× wow rate |
| `hiss` | 0…1 | 0 | Independent per-channel uniform white noise, 0.001 to 100% peak |
| `tapeSpeed` | 0 or 1 | 1 | 3.75 or 7.5 IPS crossfaded between two active histories |
| `quality` | STD or HQ | STD | STD: GRU16 at 1×; HQ: GRU32 with 2× oversampling (non-automatable) |
| `bypass` | false or true | false | Inverted Power switch, preserves PDC |

With `mix = 0`, `outputDb` remains active. `bypass` preserves the dry input. In HQ mode, the dry mix branch passes through a matching 2× polyphase IIR filter so `mix < 1` remains phase-aligned without comb filtering.

## Compatibility

Legacy unversioned presets migrate `input`/`output` to `inputDb`/`outputDb`, `drive` from 0…100 to -12…+12 dB, percentages to 0…1, `power` to inverted `bypass`, `speed` to `tapeSpeed`, and `hq` to `quality`. States prior to version 3 reset `bias` to 0.50 to preserve existing mixes; version 3+ restores the saved `bias`. States prior to version 4 migrate `quality` to `STD`; version 4 preserves `STD`/`HQ`. Migration preserves control positions without guaranteeing identical timbre to older prototypes. DAW automation lanes bound to old parameter IDs may require re-mapping. Trees from other plugins or future versions are rejected.

The XML persists `version`, desired `backend`, `device`, `model` (`nt1-chow-gru16-v1` or `nt1-chow-gru32-hq-v1`), and optional active `preset` separately from automatable APVTS parameters. Weight packs are selected by host rate (or 2× in HQ) and crossfaded by `tapeSpeed`. Tape delay memory, GRU hidden states, and in-flight GPU queues are not serialized. The `GPU` button requests CUDA and additional clicks cycle through enumerated devices. The worker handles requests during playback while keeping preparation latency fixed and notifying the host of non-parameter state changes. CPU/GPU preferences stay out of automation lists and sound presets, and button lighting follows the active execution path.
