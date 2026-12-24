# Akai 4000D Control Parity Spec

Status: approved for 0.2.0. GPU parity (section 2), Bias (section 3) and 3.75 IPS (section 4) are implemented.

Maintainer decisions:

- GPU parity ships even without a CPU reduction. Real offload has its own [spec](gpu-offload-spec.md).
- Bias uses published tape curves (option D below). Captures on a real machine and contact with the dataset authors are out of scope.
- Everything ships in 0.2.0. The maintainer resolves capture attribution before any binary release.

Sections 1 to 6 keep the analysis as reviewed, at `01f485e`.

Goal: with Akai 4000D selected, GPU, Bias and 3.75 IPS work as they do on CHOWTape, and the interface states what is measured and what is modelled.

## 1. Why the controls are locked

| Control | What the 0.2.0 prompt said | What limits it today | Kind of limit |
|---|---|---|---|
| GPU | Use CPU with a visible indication *if* the GPU cannot serve the profile. Akai on CUDA was neither required nor forbidden. | `GpuPipeline` uploads only the two CHOWTape packs. `AudioEngine::render` requests GPU only when `akai == 0`. `PanelButtons::refresh` disables the key. | Scope choice. The Akai GRU16/GRU32 shapes already match the kernels. |
| Bias | Without measurements, *prefer* disabling the correction on Akai. | `BiasResponse` was fitted to CHOWTape. The engine skips it for Akai and `Editor::timerCallback` disables the knob. | Missing data for a *measured* Bias. A *modelled* Bias is possible now. |
| 3.75 IPS | Never substitute a pack from another speed. | No 3.75 IPS pack was trained. | Missing local data, but public data exists (section 4). |

## 2. GPU

### Proposal

1. Upload the Akai packs next to the CHOWTape packs, for STD and HQ.
2. Add the family to `Job`, and select the matching weights and recurrent states in `begin()`.
3. Include the family in the generation check, so a batch from one family can never be consumed by the other.
4. In `exchange()`, compare and replace the prediction of the active family only. Keep the existing 5e-5 parity limit.
5. Keep CPU during warm-up and crossfade. GPU resumes once one family is fully active.
6. Enable the GPU key and replace the "Akai runs on CPU" tooltip.

PDC does not change. No training or new data is needed.

### Limit to accept or change

Superseded by the [offload work](gpu-offload-spec.md), also in 0.2.0. When this spec was written, GPU mode did **not** reduce CPU load for either family. The CPU still runs every model to supply the recurrent state and the fallback. In the 48 kHz stereo 256-frame serial test, median block time was 450 us for CHOWTape and 235 us for Akai. The proposal gives Akai the same GPU behaviour as CHOWTape, not a speedup.

Real offload would remove the continuous CPU path, so a late batch would have no ready replacement. That needs its own design for state ownership and recovery, and should cover both families.

### Acceptance

- Akai jobs are consumed in STD and HQ at 44.1, 48 and 96 kHz, with zero mismatches and error below 5e-5.
- Rapid family, quality, device and backend changes never consume a stale batch.
- An invalid device falls back to CPU on Akai, with stable PDC and a visible status.
- CHOWTape output is unchanged.

## 3. Bias

### What we know

- The [dataset paper](https://arxiv.org/abs/2305.16862) and [Zenodo record](https://zenodo.org/records/8085482) describe no bias sweep on the Akai. The parts reviewed do not state the bias setting used.
- The existing CHOWTape correction is itself approximate. Its residual delta energy ratio is 0.28 to 0.64.
- A probe added the CHOWTape Bias delta to the Akai output without any engine change (CPU build, 48 kHz, STD, 7.5 IPS, 0.1 sine):

| Tone change against center | 100 Hz | 1 kHz | 5 kHz | 10 kHz |
|---|---:|---:|---:|---:|
| Bias 0, CHOWTape | -1.5 dB | -7.7 dB | -10.3 dB | -12.1 dB |
| Bias 0, delta added to Akai | -2.4 dB | -7.2 dB | -4.8 dB | -3.3 dB |
| Bias 1, CHOWTape | -0.3 dB | -0.2 dB | +0.4 dB | +0.5 dB |
| Bias 1, delta added to Akai | -0.2 dB | 0.0 dB | +0.3 dB | +0.3 dB |

On the test mix, overall level moved similarly on both families (-2.4 and -1.9 dB at Bias 0). The result was stable, but the treble change at low Bias was much weaker on Akai. The two models differ in frequency response and possibly phase, so a plain sum does not transfer the effect accurately.

### Options

| | Approach | Needs | Result |
|---|---|---|---|
| A | Add the CHOWTape delta to Akai | Engine and UI change | Works now. Weaker treble effect at low Bias, as measured above. |
| B | Fit a separate correction so Akai follows the *relative* tone and level change of CHOWTape Bias | New calibration script, coefficients and tests. No recordings. | Consistent knob feel. Still modelled. |
| C | Measure the machine at several bias settings and fit or train on that | Access to an Akai 4000D, a technician and new captures | The only option that supports a claim about real Akai Bias. |

| **D (chosen)** | Follow published bias curves for a Maxell UD tape | Manufacturer's graph, digitized | Physical direction and size for the tape type. Still modelled. See [neural models](neural-models.md#modelled-akai-bias). |

Original recommendation, before D was found: **B**, with A as the prototype for a first listening check, and C as later research. Center must stay sample-identical to the current Akai output in every option. For A and B, the tooltip and documentation must say "Modelled Bias, derived from CHOWTape".

### Capture list for option C

- Confirm in the service manual how bias is adjusted on this unit. Neither source reviewed here covers it.
- At least five settings, including the nominal one, measured and logged for each channel.
- For each tape and speed: aligned input/output pairs with a pilot channel, stepped levels, sweeps and program material.
- Return to nominal at the end and repeat it, to separate bias changes from drift.

### Session compatibility

A 0.2.0 session can store Akai with Bias away from center, which currently has no effect. Enabling Bias would change its sound. If this lands before 0.2.0 is tagged, no migration is needed. After that, add XML v6 and either center Bias for older Akai sessions or keep a legacy flag.

## 4. 3.75 IPS

### What we know

- The paper states two saturation configurations: Maxell at 7.5 IPS and **Scotch at 3.75 IPS**. The dataset is listed as CC BY 4.0.
- The full archive `neural-tape-audio_AKAI.tar` is 11.5 GB (MD5 `71d03a5339f3276223ec293effe0e161`). The local `build/AKAI.tar` holds only the first 3.03 GB and contains only Maxell. The earlier "no pairs" status meant no *local* pairs.
- The disk has about 210 GB free.
- The exact Scotch files, their sample rate and their quality are unverified until the archive is downloaded.

### Proposal

1. Download the full archive to a new file, verify the MD5, and keep it outside Git.
2. Inventory the Scotch pairs. Use the 192 kHz subset for timing only, unless its content proves otherwise.
3. Add a profile option and Scotch excerpt windows to `ML/akai.py`, which currently handles only Maxell. Repeat the overlap checks and the paired study.
4. Export six packs (STD and HQ, three host rates) and extend the manifests, vectors and support matrix.
5. Run both Akai speeds in parallel, like CHOWTape, so IPS changes can crossfade. Expect Akai CPU cost to approach that of CHOWTape.
6. Label the speeds "Maxell 7.5 IPS" and "Scotch 3.75 IPS". Tape and speed change together, so the difference cannot be credited to speed alone.

The full archive may also provide source-disjoint Maxell test data, which 0.2.0 lacks.

### Acceptance

Use the 0.2.0 thresholds: validation ESR below 0.15 and below frozen CHOWTape, finite output, and C++ parity below 5e-5. Report the linear FIR baseline. If a profile fails, it stays dry and says why.

Added during the work: the first Scotch models met these limits but boosted 10 kHz by 12 to 14 dB, against 5.6 dB in the capture, and 14 kHz by about 20 dB, where the capture has no usable signal. Waveform error barely sees that range. Each Scotch model must also follow the measured response within 2 dB from 300 Hz to 12 kHz. See [neural models](neural-models.md#scotch-at-375-ips).

## 5. Decisions needed

| # | Decision | Recommendation | Blocks |
|---|---|---|---|
| 1 | Is GPU parity without a CPU reduction useful? | Yes for consistency. Treat real offload as a separate spec. | Section 2 |
| 2 | Is a modelled, clearly labelled Bias acceptable on Akai? | Yes, option B | Section 3 |
| 3 | Is an Akai 4000D available for bias captures? | Do not wait for it | Option C only |
| 4 | Download the 11.5 GB archive? | Yes | Section 4 |
| 5 | Ship as 0.2.0 or 0.3.0? | Hold the 0.2.0 tag for GPU and Bias. Put Scotch in 0.3.0 if training or review takes longer. | Session migration |
| 6 | Who resolves attribution for the training excerpts? | Maintainer, before any binary release | Distribution of all Akai packs |

## 6. Order of work

1. GPU parity. It is independent of the other items.
2. Bias prototype (A), listening check, then calibrated version (B).
3. Archive download and inventory, then Scotch training and integration.
4. Full CPU, CUDA, control, preset and REAPER checks, followed by human listening.

Each step starts with a failing test. Factory presets need their loudness rechecked on Akai after Bias and 3.75 IPS are enabled, because several of them use both.
