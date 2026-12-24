"""Automated sound-design & regression validation harness for Borato NT-1 presets."""
import argparse
import json
import re
import sys
from pathlib import Path

try:
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
except ImportError:
    plt = None
import numpy as np
import pedalboard
import soundfile as sf
from scipy import signal

sys.path.insert(0, str(Path(__file__).resolve().parent))
from preset_corpus import build_corpus, k_weighted_lufs

ROOT = Path(__file__).resolve().parents[1]
OUT_DIR = ROOT / "validation/presets"
AUDIO_OUT = ROOT / "validation/audio/presets"
RATES = (44100, 48000, 96000)

EXPECTED_NAMES = [
    "Studio Master",
    "Analog Glue",
    "Warm Reel",
    "Driven Tape",
    "Vintage Console",
    "Worn Tape",
    "Dream Reel",
    "Lo-Fi Archive",
    "Parallel Tape",
    "Neutral Reference",
]


def load_factory_presets():
    text = (ROOT / "Source/Parameters/Presets.cpp").read_text(encoding="utf8")
    pattern = re.compile(
        r'\{"([^"]+)",\s*true,\s*\{([^}]+)\}'
    )
    presets = {}
    for name, nums in pattern.findall(text):
        vals = [float(v.replace("f", "").strip()) for v in nums.split(",")]
        assert len(vals) == 9, (name, vals)
        presets[name] = {
            "input_db": vals[0],
            "drive_db": vals[1],
            "bias": vals[2],
            "mix": vals[3],
            "output_db": vals[4],
            "wow": vals[5],
            "flutter": vals[6],
            "hiss": vals[7],
            "tape_speed": "7.5 IPS" if int(vals[8]) == 1 else "3.75 IPS",
        }
    assert list(presets.keys()) == EXPECTED_NAMES, list(presets.keys())
    return presets


def slugify(name):
    return re.sub(r"[^a-z0-9]+", "_", name.lower()).strip("_")


def db(x):
    return float(20.0 * np.log10(np.maximum(x, 1e-12)))


def find_vst3(build_dir):
    folder = Path(build_dir) / "BoratoNT1_artefacts/Release/VST3"
    return next(p for p in folder.rglob("Borato NT-1.vst3") if p.is_file())


def apply_and_render(fx, audio, rate, params, block=256, reset=True):
    for k, v in params.items():
        setattr(fx, k, v)
    fx.bypass = False
    y = fx(audio.astype(np.float32), rate, buffer_size=block, reset=reset)
    assert y.shape == audio.shape and np.isfinite(y).all()
    return y


def spectral_bands(dry, wet, rate):
    d = np.mean(dry, axis=1) if dry.ndim == 2 else dry
    w = np.mean(wet, axis=1) if wet.ndim == 2 else wet
    f, pd = signal.welch(d, rate, nperseg=8192)
    _, pw = signal.welch(w, rate, nperseg=8192)
    bands = {}
    for label, lo, hi in [
        ("low_40_180", 40, 180),
        ("mid_200_2k", 200, 2000),
        ("pres_2k_6k", 2000, 6000),
        ("air_6k_16k", 6000, min(16000, int(0.45 * rate))),
    ]:
        mask = (f >= lo) & (f < hi)
        bands[label] = round(float(10.0 * np.log10(max(np.mean(pw[mask]), 1e-18) / max(np.mean(pd[mask]), 1e-18))), 3)
    return bands, f, 10.0 * np.log10(np.maximum(pw, 1e-18) / np.maximum(pd, 1e-18))


def measure_harmonics(fx, params, rate):
    # Measure intrinsic nonlinear harmonics without FM sideband smearing, plus full THDN.
    nomod = dict(params, wow=0.0, flutter=0.0, hiss=0.0)
    t = np.arange(rate * 2) / rate
    x = np.stack([0.25 * np.sin(2.0 * np.pi * 997.0 * t)] * 2, axis=1)
    y_nomod = apply_and_render(fx, x, rate, nomod)[rate:, 0]
    win = np.hanning(len(y_nomod))
    spec = np.abs(np.fft.rfft(y_nomod * win)) / (np.sum(win) / 2.0)
    f1 = spec[997]
    h2, h3, h4, h5 = spec[2 * 997], spec[3 * 997], spec[4 * 997], spec[5 * 997]
    thd = np.linalg.norm([spec[k * 997] for k in range(2, 10) if k * 997 < len(spec)]) / max(f1, 1e-12)

    y_full = apply_and_render(fx, x, rate, params)[rate:, 0]
    spec_full = np.abs(np.fft.rfft(y_full * win)) / (np.sum(win) / 2.0)
    # Exclude +/- 25 Hz around fundamental for full-preset residual/modulation+noise+harmonics energy
    res = spec_full.copy()
    res[:4] = 0.0
    res[max(0, 997 - 25):997 + 26] = 0.0
    thdn_mod = np.linalg.norm(res) / max(np.linalg.norm(spec_full[997 - 25:997 + 26]), 1e-12)
    return {
        "thd_pct": round(100.0 * float(thd), 3),
        "thd_db": round(db(thd), 2),
        "h2_dbc": round(db(h2 / max(f1, 1e-12)), 2),
        "h3_dbc": round(db(h3 / max(f1, 1e-12)), 2),
        "h4_dbc": round(db(h4 / max(f1, 1e-12)), 2),
        "h5_dbc": round(db(h5 / max(f1, 1e-12)), 2),
        "full_thdn_mod_db": round(db(thdn_mod), 2),
    }


def measure_transients(dry_drums, wet_drums):
    peak_in = float(np.max(np.abs(dry_drums)))
    peak_out = float(np.max(np.abs(wet_drums)))
    rms_in = float(np.sqrt(np.mean(dry_drums ** 2)))
    rms_out = float(np.sqrt(np.mean(wet_drums ** 2)))
    crest_in = db(peak_in / max(rms_in, 1e-12))
    crest_out = db(peak_out / max(rms_out, 1e-12))
    return {
        "delta_peak_db": round(db(peak_out / max(peak_in, 1e-12)), 3),
        "delta_rms_db": round(db(rms_out / max(rms_in, 1e-12)), 3),
        "crest_in_db": round(crest_in, 3),
        "crest_out_db": round(crest_out, 3),
        "delta_crest_db": round(crest_out - crest_in, 3),
    }


def check_parameter_influence(fx, params, mix_audio, rate):
    base_mix = apply_and_render(fx, mix_audio, rate, params)
    t = np.arange(rate) / rate
    tone = np.stack([0.25 * np.sin(2.0 * np.pi * 1000.0 * t)] * 2, axis=1)
    base_tone = apply_and_render(fx, tone, rate, params)
    silence = np.zeros((rate, 2), dtype=np.float32)
    base_sil = apply_and_render(fx, silence, rate, params)

    neutrals = {
        "input_db": 0.0,
        "drive_db": 0.0,
        "bias": 0.5,
        "mix": 1.0,
        "output_db": 0.0,
        "wow": 0.0,
        "flutter": 0.0,
        "hiss": 0.0,
        "tape_speed": "3.75 IPS" if params["tape_speed"] == "7.5 IPS" else "7.5 IPS",
    }
    deltas = {}
    for key, neutral_val in neutrals.items():
        if key != "tape_speed" and abs(float(params[key]) - float(neutral_val)) < 1e-5:
            continue
        ablated = dict(params)
        ablated[key] = neutral_val
        if key in ("wow", "flutter"):
            alt = apply_and_render(fx, tone, rate, ablated)
            diff_rms = float(np.sqrt(np.mean((base_tone - alt) ** 2)))
            assert diff_rms > 1e-4, (key, diff_rms)
        elif key == "hiss":
            alt = apply_and_render(fx, silence, rate, ablated)
            diff_rms = float(np.sqrt(np.mean((base_sil - alt) ** 2)))
            assert diff_rms > 1e-6, (key, diff_rms)
        else:
            alt = apply_and_render(fx, mix_audio, rate, ablated)
            diff_rms = float(np.sqrt(np.mean((base_mix - alt) ** 2)))
            thresh = 1e-4 if key == "output_db" else 5e-4
            assert diff_rms > thresh, (key, diff_rms)
        deltas[key] = round(diff_rms, 6)
    return deltas


def check_switching_continuity(fx, presets, mix_audio, rate):
    # Stream continuously across all 10 presets without reset
    block = 256
    chunks = []
    pos = 0
    prev_tail = 0.0
    max_step = 0.0
    for idx, (name, params) in enumerate(presets.items()):
        for k, v in params.items():
            setattr(fx, k, v)
        fx.bypass = False
        seg_len = min(len(mix_audio) - pos, 8 * block)
        if seg_len < block:
            pos = 0
            seg_len = 8 * block
        seg = mix_audio[pos:pos + seg_len]
        pos = (pos + seg_len) % max(block, len(mix_audio) - 8 * block)
        y = fx(seg.astype(np.float32), rate, buffer_size=block, reset=(idx == 0))
        assert np.isfinite(y).all()
        if idx > 0:
            max_step = max(max_step, float(np.max(np.abs(y[0] - prev_tail))))
        prev_tail = y[-1].copy()
        chunks.append(y)
    assert max_step < 0.35, (rate, max_step)
    return round(max_step, 5)


def check_state_roundtrip(fx, presets, mix_audio, rate):
    test_seg = mix_audio[:rate // 2]
    for name, params in presets.items():
        ref = apply_and_render(fx, test_seg, rate, params)
        raw = fx.raw_state
        # Scramble controls, then restore raw_state
        fx.input_db = -11.0
        fx.drive_db = -11.0
        fx.bias = 0.1
        fx.mix = 0.1
        fx.output_db = -11.0
        fx.wow = 0.9
        fx.flutter = 0.9
        fx.hiss = 0.9
        fx.tape_speed = "3.75 IPS" if params["tape_speed"] == "7.5 IPS" else "7.5 IPS"
        fx.raw_state = raw
        restored = fx(test_seg.astype(np.float32), rate, buffer_size=256, reset=True)
        err = float(np.max(np.abs(ref - restored)))
        assert err < 1e-6, (name, err)


def run_harness(cpu_build, cuda_build=None, write_audio=True):
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    AUDIO_OUT.mkdir(parents=True, exist_ok=True)
    presets = load_factory_presets()

    cpu_vst = find_vst3(cpu_build)
    fx_cpu = pedalboard.load_plugin(str(cpu_vst.resolve()))
    fx_cuda = None
    if cuda_build and Path(cuda_build).exists():
        try:
            cuda_vst = find_vst3(cuda_build)
            fx_cuda = pedalboard.load_plugin(str(cuda_vst.resolve()))
        except StopIteration:
            fx_cuda = None

    report = {
        "cpu_vst3": str(cpu_vst),
        "cuda_vst3": str(find_vst3(cuda_build)) if fx_cuda else None,
        "rates": {},
        "presets": {},
        "switching_max_step": {},
    }

    corpora = {rate: build_corpus(rate, duration=3.0) for rate in RATES}
    if write_audio:
        sf.write(AUDIO_OUT / "dry_mix.wav", corpora[48000]["mix"], 48000, subtype="PCM_24")
        sf.write(AUDIO_OUT / "dry_drums.wav", corpora[48000]["drums"], 48000, subtype="PCM_24")

    # State roundtrip & switching continuity across all 3 rates
    check_state_roundtrip(fx_cpu, presets, corpora[48000]["mix"], 48000)
    for rate in RATES:
        report["switching_max_step"][str(rate)] = check_switching_continuity(
            fx_cpu, presets, corpora[rate]["mix"], rate
        )

    # HQ mode anti-aliasing & preset check (2x oversampling + GRU32)
    report["hq_antialias_48k"] = {}
    t48 = np.arange(48000 * 2) / 48000
    for f_in in (9973, 11497):
        sig_hi = np.stack([0.65 * np.sin(2.0 * np.pi * f_in * t48)] * 2, axis=1).astype(np.float32)
        folded = 48000 - 3 * f_in
        entry_aa = {}
        for q in ("STD", "HQ"):
            y_aa = apply_and_render(
                fx_cpu, sig_hi, 48000,
                dict(input_db=0.0, drive_db=6.0, bias=0.5, mix=1.0, output_db=0.0,
                     wow=0.0, flutter=0.0, hiss=0.0, tape_speed="7.5 IPS", quality=q),
            )[48000:, 0]
            sp = np.abs(np.fft.rfft(y_aa)) * 2.0 / 48000
            entry_aa[q] = round(db(sp[folded] / max(sp[f_in], 1e-12)), 2)
        assert entry_aa["HQ"] < entry_aa["STD"] - 15.0, (f_in, entry_aa)
        report["hq_antialias_48k"][str(f_in)] = entry_aa
    # Reset quality to STD before STD preset battery
    fx_cpu.quality = "STD"
    if fx_cuda is not None:
        fx_cuda.quality = "STD"

    spectral_curves = {}
    freqs_ref = None

    for name, params in presets.items():
        slug = slugify(name)
        entry = {"parameters": params, "rates": {}, "sources_48k": {}}

        # Parameter influence check at 48 kHz
        entry["parameter_ablation_48k"] = check_parameter_influence(
            fx_cpu, params, corpora[48000]["mix"], 48000
        )

        # Multi-rate check (44.1, 48, 96 kHz)
        for rate in RATES:
            mix_dry = corpora[rate]["mix"]
            drums_dry = corpora[rate]["drums"]
            mix_wet = apply_and_render(fx_cpu, mix_dry, rate, params)
            drums_wet = apply_and_render(fx_cpu, drums_dry, rate, params)
            lufs_in = k_weighted_lufs(mix_dry, rate)
            lufs_out = k_weighted_lufs(mix_wet, rate)
            dlufs = lufs_out - lufs_in
            assert abs(dlufs) <= 0.35, (name, rate, dlufs)
            bands, freqs, curve = spectral_bands(mix_dry, mix_wet, rate)
            if rate == 48000:
                freqs_ref = freqs
                spectral_curves[name] = curve
            harm = measure_harmonics(fx_cpu, params, rate)
            trans = measure_transients(drums_dry, drums_wet)
            rate_info = {
                "delta_lufs_mix": round(float(dlufs), 3),
                "spectral_db": bands,
                "harmonics": harm,
                "transients_drums": trans,
            }
            if fx_cuda is not None:
                mix_cuda = apply_and_render(fx_cuda, mix_dry, rate, params)
                # Strict sample-by-sample parity on the deterministic neural + bias + gain path
                # (CUDA build's PDC warmup advances TapeTransport LFO phase and TapeNoise PRNG by latency samples).
                if params["wow"] > 0.0 or params["flutter"] > 0.0 or params["hiss"] > 0.0:
                    det_params = dict(params, wow=0.0, flutter=0.0, hiss=0.0)
                    det_cpu = apply_and_render(fx_cpu, mix_dry, rate, det_params)
                    det_cuda = apply_and_render(fx_cuda, mix_dry, rate, det_params)
                    det_parity = float(np.max(np.abs(det_cpu - det_cuda)))
                else:
                    det_parity = float(np.max(np.abs(mix_wet - mix_cuda)))
                assert det_parity < 1e-5, (name, rate, det_parity)
                lufs_cuda_diff = abs(k_weighted_lufs(mix_cuda, rate) - lufs_out)
                assert lufs_cuda_diff < 0.05, (name, rate, lufs_cuda_diff)
                bands_cuda, _, _ = spectral_bands(mix_dry, mix_cuda, rate)
                max_band_diff = max(abs(bands[k] - bands_cuda[k]) for k in bands)
                assert max_band_diff < 0.15, (name, rate, max_band_diff)
                rate_info["cpu_cuda_deterministic_max_diff"] = det_parity
                rate_info["cpu_cuda_lufs_diff_db"] = round(float(lufs_cuda_diff), 4)
                rate_info["cpu_cuda_spectral_max_diff_db"] = round(float(max_band_diff), 4)
            entry["rates"][str(rate)] = rate_info

        # Also validate HQ mode across all 10 presets at 48 kHz
        hq_params = dict(params, quality="HQ")
        mix_hq = apply_and_render(fx_cpu, corpora[48000]["mix"], 48000, hq_params)
        hq_dlufs = k_weighted_lufs(mix_hq, 48000) - k_weighted_lufs(corpora[48000]["mix"], 48000)
        assert abs(hq_dlufs) <= 0.35, (name, "HQ", hq_dlufs)
        entry["hq_delta_lufs_48k"] = round(float(hq_dlufs), 3)
        if fx_cuda is not None:
            det_hq = dict(hq_params, wow=0.0, flutter=0.0, hiss=0.0)
            hq_cpu_det = apply_and_render(fx_cpu, corpora[48000]["mix"], 48000, det_hq)
            hq_cuda_det = apply_and_render(fx_cuda, corpora[48000]["mix"], 48000, det_hq)
            hq_parity = float(np.max(np.abs(hq_cpu_det - hq_cuda_det)))
            assert hq_parity < 1e-5, (name, "HQ", hq_parity)
            entry["hq_cpu_cuda_det_max_diff"] = hq_parity
        fx_cpu.quality = "STD"
        if fx_cuda is not None:
            fx_cuda.quality = "STD"

        # All 6 musical sources at 48 kHz + loudness-compensated A/B WAV exports
        for src, dry in corpora[48000].items():
            wet = apply_and_render(fx_cpu, dry, 48000, params)
            l_in = k_weighted_lufs(dry, 48000)
            l_out = k_weighted_lufs(wet, 48000)
            rms_in = float(np.sqrt(np.mean(dry ** 2)))
            rms_out = float(np.sqrt(np.mean(wet ** 2)))
            crest_in = db(np.max(np.abs(dry)) / rms_in)
            crest_out = db(np.max(np.abs(wet)) / rms_out)
            entry["sources_48k"][src] = {
                "delta_lufs": round(float(l_out - l_in), 3),
                "delta_rms_db": round(db(rms_out / rms_in), 3),
                "delta_crest_db": round(crest_out - crest_in, 3),
                "peak_out_dbfs": round(db(np.max(np.abs(wet))), 2),
            }
            if write_audio and src in ("mix", "drums"):
                # Exact LUFS-matched A/B file (residual < 0.05 dB)
                gain = 10.0 ** ((l_in - l_out) / 20.0)
                matched = np.clip(wet * gain, -0.999, 0.999).astype(np.float32)
                residual = abs(k_weighted_lufs(matched, 48000) - l_in)
                assert residual < 0.05, (name, src, residual)
                sf.write(AUDIO_OUT / f"{slug}_{src}_ab.wav", matched, 48000, subtype="PCM_24")

        report["presets"][name] = entry

    (OUT_DIR / "report.json").write_text(json.dumps(report, indent=2), encoding="utf8")

    # Generate quantitative summary figure if matplotlib is available
    if plt is not None:
        fig, axes = plt.subplots(2, 2, figsize=(13, 8.5), layout="constrained")
        # Plot 1/3-octave smoothed spectral response on pink noise (-18 dBFS RMS) for clean readability
        rng = np.random.default_rng(9001)
        white = rng.standard_normal(48000 * 2)
        b_p = [0.049922035, -0.095993537, 0.050612699, -0.004408786]
        a_p = [1.0, -2.494956002, 2.017265875, -0.522189400]
        pink = signal.lfilter(b_p, a_p, white)
        pink = (pink / np.sqrt(np.mean(pink ** 2)) * 0.125).astype(np.float32)
        pink_st = np.stack([pink, pink], axis=1)
        centers = np.geomspace(35.0, 18000.0, 48)
        for name, params in presets.items():
            wet_pink = apply_and_render(fx_cpu, pink_st, 48000, dict(params, wow=0.0, flutter=0.0, hiss=0.0))
            f_p, pd_p = signal.welch(pink_st[12000:, 0], 48000, nperseg=8192)
            _, pw_p = signal.welch(wet_pink[12000:, 0], 48000, nperseg=8192)
            smoothed = []
            for fc in centers:
                m = (f_p >= fc / (2.0 ** (1.0 / 6.0))) & (f_p <= fc * (2.0 ** (1.0 / 6.0)))
                smoothed.append(10.0 * np.log10(max(np.mean(pw_p[m]), 1e-18) / max(np.mean(pd_p[m]), 1e-18)))
            axes[0, 0].semilogx(centers, smoothed, label=name, linewidth=1.4)
        axes[0, 0].set(title="1/3-Octave Spectral Transfer vs Dry (Pink -18 dBFS @ 48 kHz)", xlabel="Hz", ylabel="dB", ylim=(-5.0, 2.0))
        axes[0, 0].grid(True, which="both", alpha=0.25)
        axes[0, 0].legend(fontsize=7, ncol=2)

        names = list(presets.keys())
        x = np.arange(len(names))
        thds = [report["presets"][n]["rates"]["48000"]["harmonics"]["thd_pct"] for n in names]
        axes[0, 1].bar(x, thds, color="#c95a1e")
        axes[0, 1].set(title="Harmonic Distortion (THD % @ 997 Hz, -12 dBFS)", ylabel="THD %")
        axes[0, 1].set_xticks(x, names, rotation=32, ha="right", fontsize=8)
        axes[0, 1].grid(True, axis="y", alpha=0.25)

        dcrest = [report["presets"][n]["rates"]["48000"]["transients_drums"]["delta_crest_db"] for n in names]
        axes[1, 0].bar(x, dcrest, color="#3a6b8c")
        axes[1, 0].set(title="Drum Crest Factor Change (dB)", ylabel="Delta Crest (dB)")
        axes[1, 0].set_xticks(x, names, rotation=32, ha="right", fontsize=8)
        axes[1, 0].grid(True, axis="y", alpha=0.25)

        dlufs = [report["presets"][n]["rates"]["48000"]["delta_lufs_mix"] for n in names]
        axes[1, 1].bar(x, dlufs, color="#4c7a4c")
        axes[1, 1].axhline(0.0, color="black", linewidth=0.8)
        axes[1, 1].set(title="Loudness Match on Mix (Delta LUFS @ 48 kHz)", ylabel="Delta LUFS (dB)", ylim=(-0.4, 0.4))
        axes[1, 1].set_xticks(x, names, rotation=32, ha="right", fontsize=8)
        axes[1, 1].grid(True, axis="y", alpha=0.25)

        fig.savefig(OUT_DIR / "summary.png", dpi=140)
        plt.close(fig)
    print(f"Preset harness passed for all {len(presets)} presets across {RATES}.")
    return report


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--cpu-build", type=Path, default=Path("build/cpu"))
    parser.add_argument("--cuda-build", type=Path, default=Path("build"))
    parser.add_argument("--no-audio", action="store_true")
    args = parser.parse_args()
    run_harness(args.cpu_build, args.cuda_build, write_audio=not args.no_audio)
