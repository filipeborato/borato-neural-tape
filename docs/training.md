# Reproducing Experiments on Windows

Run commands from the repository root. Reproduction used Python 3.12.10 in local virtualenvs, PyTorch 2.8.0 CPU for reference paper inference, and `cu128` for training.

~~~powershell
git clone https://github.com/01tot10/neural-tape-modeling build/research
git -C build/research checkout 228b6e366d0d895e7562a3035fdbd5ff816c442f
uv venv build/ml --python 3.12
uv pip install --python build/ml/Scripts/python.exe --extra-index-url https://download.pytorch.org/whl/cu128 --index-strategy unsafe-best-match -r ML/windows-cu128.lock
$python = 'build/ml/Scripts/python.exe'
& $python ML/reproduce.py
~~~

For CPU-only Python, use `ML/requirements.txt` with the PyTorch CPU wheel index. Local reproduction outputs live in `build/reproduction` and [reproduction.json](../validation/reproduction.json).

## Synthetic Training (STD & HQ)

[CHOWTape 2.11.4 Windows release](https://github.com/jatinchowdhury18/AnalogTapeModel/releases/tag/v2.11.4) was extracted locally with `innoextract 1.9` (`Contents/x86_64-win/CHOWTapeModel.vst3` copied to `build/CHOWTapeModel.vst3`, verified by SHA-256). [teacher.json](../validation/teacher.json) records plugin configuration and impulse lag. NR8 and linear-phase oversampling are enabled in the teacher while modulation, tone, and degradation are turned off.

~~~powershell
& $python ML/teacher.py
& $python ML/teacher.py --hq
& $python ML/train.py ablation --steps 300
& $python ML/compare_losses.py
& $python ML/train.py profiles --loss mae --steps 3000
& $python ML/train.py pair --profile 96000-7.5 --loss mae --context 384 --steps 4000
& $python ML/train.py pair --profile 96000-3.75 --loss mae --context 384 --steps 4000
& $python ML/train.py hq
& $python ML/export.py --publish --publish-hq
~~~

Each profile uses ten 4-second training seeds (0–9) and separate 4-second validation (100) and test (200) seeds. Training uses 48 windows per step, non-grad context (64–512 samples depending on rate), 320 loss samples, Adam, gradient clipping at 1.0, and cosine LR schedule. `ML/export.py` writes candidates to `build/vectors`; `--publish` exports the 6 STD `GRU16` packs and `--publish-hq` exports the 6 HQ `GRU32` packs to `Models/` and `Tests/Vectors/`.

## Physical Tape Data

The [Zenodo dataset](https://zenodo.org/records/8085482) includes Akai 4000D Maxell/Scotch captures. The first local research used only Maxell 7.5 IPS at 44.1 kHz (`--subset` validates the local partial prefix SHA-256).

~~~powershell
& $python ML/datasets.py AKAI 'AKAI_IPS[7.5]_MAXELL' --subset
& $python Tests/test_alignment.py
& $python ML/train.py pair --profile 'AKAI_IPS[7.5]_MAXELL-44100' --loss mae --steps 3000
& $python ML/export.py
~~~

No Zenodo audio or third-party checkpoint is bundled in the plugin.

## Bias Calibration

Run `python ML/calibrate_bias.py` for STD (`Models/Bias.inc`, [validation/bias.json](../validation/bias.json)) and `python ML/calibrate_bias.py --hq` for HQ (`Models/BiasHQ.inc`, [validation/bias-hq.json](../validation/bias-hq.json)). The script records the same excitation (seeds 11–13 train, seed 211 test) across CHOWTape `tape_bias` anchors `0, 0.25, 0.50, 0.75, 1.0` and fits a 12-feature causal ridge regression predicting only the delta relative to `0.50`. Center position (`0.50`) yields exact zero correction while keeping filter memory updated. Across non-center test positions, residual delta energy ratios span `0.2804–0.6358` (STD) and `0.4101–0.6358` (HQ). `Tests/test_controls.py` verifies VST3 output against Python across interpolated bias points.

## 0.2.0 Maxell experiment

Use the existing authorized local archive at build/AKAI.tar. The loader does not fetch recordings. The official full archive MD5 is 71d03a5339f3276223ec293effe0e161. Only its first 3,033,886,720 bytes were locally available, with SHA-256 484ce9165c88ea80256caae26fcec8612b7b85e0520f3ff4451049f97511b096. A full-file checksum cannot be inferred. The last Train member is incomplete and only its verified early window is used. The historical subset deliberately reproduces the old overlapping pilot.

For the local comparison, keep the six matching 7.5 IPS CHOW checkpoints from the synthetic commands in build/runs. Run from the repository root.

~~~powershell
$python = 'build/ml/Scripts/python.exe'
& $python Tests/test_alignment.py
& $python ML/akai.py --batch 48
& $python ML/export.py --akai build/v02/maxell
& $python Tests/test_export.py
& $python ML/audit_exp2.py
~~~

The study resumes completed trials under build/v02/maxell or build/v02/scotch, with separate raw windows, resampled pairs, checkpoint files, validation logs, input hashes and results. Start with a new working directory for changed data or training settings. The audit script requires the reproduction outputs. Without --subset, datasets.py verifies the full archive MD5 and streams matched MiniPulse100 WAV members via temporary files. Use only cleared profiles. The seconds option specifies bounded processing windows in full mode. The generic importer detects identical prefixes and malformed pairs. Check recording IDs and near duplicates separately before training.

## 0.2.0 Scotch experiment

Scotch needs the full archive (11,548,002,852 bytes) at build/v02/full/AKAI-full.tar. The script checks the official MD5 before it reads any audio.

~~~powershell
& $python ML/akai.py --tape scotch
& $python ML/export.py --akai build/v02/scotch
& $python Tests/test_export.py
~~~

## Shared Akai training steps

Every target, including validation and test, is delayed by 0.030 ms (Maxell) or 0.048 ms (Scotch), because it leads the input and a causal model would boost treble to follow it. Train also gets a second copy with weak noise above 1.5 kHz, passed through the measured response ([Maxell](../validation/akai-maxell-response.json), [Scotch](../validation/akai-scotch-response.json)). A 12 dB/octave roll-off is assumed above 12 kHz, where the capture has no usable signal. Selection also rejects models that miss the measured response by 2 dB between 300 Hz and 12 kHz, or that change by 5e-5 between float32 and float64.

The [dataset record](https://zenodo.org/records/8085482) distinguishes MiniPulse100 saturation pairs, Mini192kHzPulse100 delay data, Silence noise captures and diagnostic sweeps/sines. The 192 kHz Scotch addition does not establish saturation coverage. Both tapes were verified locally at 44.1 kHz. All other Akai rates are polyphase resamplings of the aligned 44.1 kHz pairs. Upsampling adds no measured bandwidth.
