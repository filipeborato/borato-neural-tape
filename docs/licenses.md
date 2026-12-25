# Licenses and Distribution

The license for new source code and the original CHOWTape-derived weights is [AGPL-3.0-only](../LICENSE), aligned with [JUCE's open-source option](https://juce.com/get-juce/) and the 9.0.7 license file. Compiled binaries may not be treated as closed-source software. When distributing binaries, provide corresponding source code and build scripts, preserve notices, review AGPL Section 13 for network interaction, and verify each component's terms. No external release has been published yet. Ownership and redistribution rights for the supplied visual artwork must be confirmed by the maintainer before publishing. No Segoe UI font file is bundled.

| Component | Usage and License |
|---|---|
| [JUCE](JUCE-LICENSE.md) | 9.0.7, AGPLv3 or commercial license. Installation [SPDX](JUCE.spdx.json) inventory |
| [VST3 SDK](VST3-LICENSE.txt) | MIT in this JUCE version; retain Steinberg notice |
| [ASIO](ASIO-LICENSE.txt) | GPLv3 option bundled with JUCE; GPLv3/AGPLv3 compatibility per Section 13 |
| [neural-tape-modeling](neural-tape-MIT.txt) | MIT code, local checkout for reference inference; upstream weights are not redistributed |
| [Zenodo 8085482](https://zenodo.org/records/8085482) | CC BY 4.0; attribution and modifications in [THIRD_PARTY_NOTICES](../THIRD_PARTY_NOTICES). Review underlying recording rights before redistributing audio |
| [CHOWTape](https://github.com/jatinchowdhury18/AnalogTapeModel) & [Pedalboard](https://github.com/spotify/pedalboard/blob/master/LICENSE) | GPLv3, invoked externally for training and black-box measurements |
| PyTorch & torchaudio | BSD-3-Clause; CUDA dependencies subject to NVIDIA terms (Python development only) |
| NumPy & SciPy | BSD-3-Clause |
| SoundFile & libsndfile | BSD-3-Clause and LGPL, respectively |
| [Auraloss](https://github.com/csteinmetz1/auraloss/blob/main/LICENSE), librosa, Matplotlib | Apache-2.0, ISC, and PSF-based Matplotlib license (development only) |
| resvg-py & Pillow | Asset generation tools; check resvg dependency licenses and Pillow HPND before redistributing tools |
| RTNeural, NAM & NAM Core | BSD-3-Clause, MIT, and MIT references only; no code or models imported |
| GPU Audio SDK | [Inspected repository](https://github.com/gpuaudio/gpuaudio-sdk/blob/4cde62009594e0f4f1db712d27be4fea8b0d06c8/LICENSE) under CC BY-NC-SA 4.0; non-commercial restriction incompatible with general distribution, excluded from build |
| CUDA Toolkit | [EULA and supplement](https://docs.nvidia.com/cuda/eula/index.html). Experimental build links static `cudart`. Review redistributables and license compatibility before any distribution; do not bundle SDK or driver |

Research and rendering dependencies remain outside the CPU VST3 binary. The packaged ZIP does not replace a full corresponding source archive. This technical inventory is not legal advice.

## Akai packs

Mikkonen, Wright, Moliner and Valimaki released the [Magnetic Tape Recorder Dataset v1.1.0](https://zenodo.org/records/8085482) under CC BY 4.0. The underlying [SignalTrain LA2A v1.1](https://zenodo.org/records/3824876) record by Colburn and Hawley also lists CC BY 4.0 and describes generated, licensed and author-owned sources. The Maxell and Scotch experiments use excerpts from the official archive, kept in the maintainer's local cache. The maintainer approved distributing the trained Akai packs on 2026-12-24, based on these published licenses and with attribution in [THIRD_PARTY_NOTICES](../THIRD_PARTY_NOTICES). Clip-level attribution and original recording identities were not reviewed separately and remain unresolved. No archive, physical recording, pilot channel, third-party checkpoint or training environment is bundled. The MIT notice covers reference code. It does not establish a license for external checkpoints.
