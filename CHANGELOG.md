# Change log

## 0.2.0 local evaluation

- Select CHOWTape or Akai 4000D from the upper display. XML v5 retains the model independently per instance. Older sessions open on CHOWTape.
- Added 12 Akai packs for STD and HQ: Maxell at 7.5 IPS and Scotch at 3.75 IPS. The existing 12 CHOWTape packs and all 11 host parameters are unchanged.
- Added a 256-frame warm-up and a 20 ms linear model transition. Unsupported host rates pass dry.
- Akai runs on CUDA with the same delay and CPU safety path as CHOWTape. GPU mode does not reduce CPU load. See the [offload spec](docs/gpu-offload-spec.md).
- Bias works on Akai as a modelled effect based on published Maxell UD50/35 curves. Left is brighter and dirtier, right is darker. This treble direction differs from CHOWTape. Center keeps the captured sound.
- Added dataset checks, pack metadata and paired studies. The Scotch study also checks the treble against the captured response, because waveform error barely sees it. Independent source verification, human listening and distribution review remain open.

## 0.1.0

Introduced the preset system, validation harness and 2x HQ mode.
