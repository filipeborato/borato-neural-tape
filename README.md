# Borato Neural Tape NT-1

Click the amber display above IPS or focus it and press Return to choose **CHOWTape** or **Akai 4000D**. Both run offline on CPU. The 12 CHOWTape 2.11.4 packs are unchanged. Twelve new packs were trained on aligned Akai 4000D captures. See the [support matrix](validation/model-matrix.csv), [study](docs/neural-models.md) and [change log](CHANGELOG.md).

| Model | Tape | IPS | Host kHz | Quality | Execution |
|---|---|---|---|---|---|
| CHOWTape | Virtual Tape | 3.75 / 7.5 | 44.1 / 48 / 96 | STD / HQ | CPU or experimental CUDA |
| Akai 4000D | Maxell | 7.5 | 44.1 / 48 / 96 | STD / HQ | CPU or experimental CUDA |
| Akai 4000D | Scotch | 3.75 | 44.1 / 48 / 96 | STD / HQ | CPU or experimental CUDA |

For a comparison in REAPER, load the local VST3, choose Neutral Reference at 7.5 IPS, loop a region and switch the display. Save and reopen the project. The selection belongs to each instance. Switching preserves your output setting. Perceived loudness can differ. On Akai, Bias is modelled from published Maxell UD curves, not measured on the recorder: left is brighter and dirtier, right is darker, and center is the captured sound. Left is the brighter side on both models. The CHOWTape knob ran the other way in 0.1.0. Old sessions are converted, but Bias automation is not. On Akai, the IPS switch changes tape and speed together, as in the captures: Scotch at 3.75 IPS and Maxell at 7.5 IPS. The Scotch capture is naturally brighter, about 6 dB up between 6 and 10 kHz.

![JUCE Panel](validation/resized.png)

## Evaluation

Listen to [the dry input](validation/audio/dry.wav) and [the REAPER render](validation/audio/reaper.wav). To compare against the teacher at the same scale, use [excitation](validation/audio/source.wav), [CHOWTape](validation/audio/teacher.wav), and [NT-1](validation/audio/prediction.wav). The two groups use different test signals. See [results and limits](docs/results.md) and [presets and validation harness](docs/presets.md).

Use 44.1, 48, or 96 kHz; other sample rates pass dry audio. Start at low output volume and set Mix to 1 when auditioning the processed path. On CHOWTape, Bias responds to knob drag and host automation, preserving the original GRU signal at 0.50. **STD** runs `GRU16` at the native rate, and **HQ** enables 2× oversampling (polyphase IIR) with dedicated `GRU32` models (88.2, 96, and 192 kHz) for anti-aliasing.

Use the CUDA build variant to switch between CPU and GPU while audio is running. The display shows three dots until valid GPU audio arrives and falls back to `CPU` if initialization fails. The lit button follows the active processing path. In GPU mode the CPU stops running the neural models and only fills in for late batches. Eight stereo instances at 48 kHz need 92% less audio-thread time in STD and 97% less in HQ on the test PC. See [measurements](docs/gpu-backends.md#cpu-against-gpu). The CUDA variant reserves 512 to 1,408 samples of PDC even when running on CPU. For zero latency, use the CPU-only build. Both variants share the same VST3 plugin identifier.

## Automated Review

After building, run from the repository root. The `-Reaper` switch uses isolated test instances configured in `build/host` and verifies the loaded plugin path before rendering. Omitting `-Reaper` runs the Standalone and Pedalboard VST3 checks. Execute the CPU and CUDA variants sequentially since they share the capture folder. Set `-Python` and `-VisualPython` to point to the Python environments with ML dependencies and Pillow, respectively.

~~~powershell
.\Tests\review.ps1
.\Tests\review.ps1 -Cuda
~~~

See [tested gestures](validation/gestures.csv), [backend switches](validation/switch.txt), [GPU panel](validation/gpu.png), [automation](validation/automation.png), and [Bias-automated render](validation/audio/automated.wav).

## Build and Test

Local environment: Windows 11, CMake 4.3.2, Visual Studio 2026, C++20, JUCE 9.0.7 at `C:/JUCE`. Run commands from the repository root. Use `-DJUCE_DIR` to point to another JUCE 9.0.7 checkout. There is no automatic system install; copy the full `.vst3` directory if installing manually. CPU and CUDA share the same plugin identifier — install only one variant.

~~~powershell
cmake -S . -B build/cpu -A x64 -DNT1_CUDA=OFF
cmake --build build/cpu --config Release --parallel 6
ctest --test-dir build/cpu -C Release --output-on-failure --timeout 120
~~~

Build the local CPU evaluation ZIP from a Git checkout. This separate build excludes test instrumentation. JUCE is required only for rebuilding.

~~~powershell
cmake -S . -B build/v02/distribution -A x64 -DNT1_CUDA=OFF -DBUILD_TESTING=OFF
cmake --build build/v02/distribution --config Release --parallel 6
python tools/package_cpu.py
~~~

The ZIP at `build/Borato-NT1-0.2.0-CPU-Windows-x64.zip` includes tracked sources, documentation, weights and evidence. Attribution for the Akai recordings is in [THIRD_PARTY_NOTICES](THIRD_PARTY_NOTICES) and [licenses](docs/licenses.md).

CPU artifacts are placed in `build/cpu/BoratoNT1_artefacts/Release` under `Standalone` and `VST3`. For the local CUDA Toolkit 13.4, MSVC, and RTX 4060 build, use the preset below; artifacts are written to `build/BoratoNT1_artefacts/Release`.

~~~powershell
cmake --preset windows -DNT1_CUDA=ON
cmake --build --preset release
ctest --preset release --timeout 120
~~~

The `ShippedModels` CTest compares the bundled weights against PyTorch reference vectors. `NeuralEquivalence` appears when `build/vectors` exists at configure time. `NT1Standalone` launches an isolated instance, validates audio, captures screenshots, and records benchmarks. `CudaCheck` requires compatible NVIDIA hardware. Pass `-DBUILD_TESTING=OFF` to strip test instrumentation. The CPU CI workflow in [.github/workflows](.github/workflows/windows.yml) has not been executed remotely yet.

## Documentation

- [Architecture](docs/architecture.md) and [APVTS contract & migration](docs/parameter-contract.md)
- [Presets and validation harness](docs/presets.md)
- [Neural models and evidence](docs/neural-models.md) and [training guide](docs/training.md)
- [GPU and PDC](docs/gpu-backends.md), [real-time safety review](docs/realtime-safety.md), and [validation results](docs/results.md)
- [Licenses](docs/licenses.md), [AGPLv3](LICENSE), and [third-party notices](THIRD_PARTY_NOTICES)

## User Interface

The [master SVG](assets/Borato-NT1-Vector-Master.svg) remains the visual source of truth. Regenerating assets requires Segoe UI on Windows as a development step; rebuild afterward.

~~~powershell
python -m venv build/venv
build/venv/Scripts/python -m pip install resvg-py==0.5.0 Pillow==12.2.0
build/venv/Scripts/python tools/generate_ui_assets.py
~~~

To verify compositing after building and running CTest, run:

~~~powershell
build/venv/Scripts/python tools/validate_ui_assets.py --standalone
~~~

## Layers and Coordinates

The generator validates IDs and hierarchy, keeps ancestors and `<defs>`, and hides unselected branches only in the in-memory XML tree. The [layout manifest](assets/generated/layout-manifest.json) records crop bounds in original viewBox coordinates. PNG assets bake initial rotations; the editor applies only angular deltas around each global pivot. Knob scales and shadows are drawn before sliders; `KnobLook` rotates the body between -135° and +135° and paints the fixed specular overlay.

The transport plate, drop shadows, specular arcs, and counter-rotated hubs stay fixed, while internal tape, flanges, and windows rotate. VU angles are interpolated from tick marks extracted from the SVG. Needle shadow and needle use distinct local pivots, (187.5, 209.5) and (182, 205). Rounded clipping is applied in JUCE with the glass overlay on top.

CMake packages 1× and 2× PNGs plus the manifest into binary resources. The editor shares decoded assets across instances, and resolution follows physical display scale. Python, Inkscape, and the raw SVG stay outside plugin runtime.

[Inkscape 1.4.4](validation/inkscape-buttons.png) dropped Power symbols and active legends using `txt-glow-warm`, whereas [resvg](validation/resvg-buttons.png) and [Chromium](validation/chromium.png) preserved them. VUs use mean-rectified level with 100 ms response and 0 VU calibrated to a -18 dBFS peak sine wave. Reels are illustrative. The LED display shows temporary readouts and the model menu, effective family and DRY indication. Backend and preparation state can be inspected via tooltips on the CPU and GPU keys.
