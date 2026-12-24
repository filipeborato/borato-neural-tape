"""Independent sources per split. Only the excitation is scaled, before recording."""
import argparse
import hashlib
import json
from pathlib import Path

import numpy as np
import pedalboard
from scipy import signal

VST = Path("build/CHOWTapeModel.vst3")
HASH = "74a566d37e38665dcc5a6d8c7d7ad35a2f297cf13793aecd69e8e656d23720f2"
DATA = Path("build/pairs")
RATES = [48000, 44100, 96000]
HQ_RATES = [88200, 96000, 192000]
SPEEDS = [7.5, 3.75]


def excitation(seed, rate, seconds=4):
    rng = np.random.default_rng(seed)
    pieces = []
    for _ in range(10 * seconds):
        t = np.arange(rate // 10) / rate
        f = np.exp(rng.uniform(np.log(35), np.log(4500)))
        phase = 2*np.pi*f*t
        tone = np.sin(phase + rng.random()*6)
        noise = rng.standard_normal(t.size)
        low = signal.sosfilt(signal.butter(2, f, fs=rate, output="sos"), noise)
        chord = tone + np.sin(1.5*phase) + np.sin(2.01*phase)
        transient = np.exp(-35*t)*(np.sin(phase*(1-2*t)) + .1*noise)
        x = [tone, low, noise, chord, transient, signal.sawtooth(phase)][rng.integers(6)]
        pieces.append(x * (rng.uniform(.04, 1.4) / np.max(np.abs(x))))
    return np.concatenate(pieces).astype("f")


def record(fx, x, rate, lag):
    pad = 8192
    y = fx(np.pad(x, pad), rate)
    y = y[pad+lag:pad+lag+len(x)]
    assert x.shape == y.shape and np.all(np.isfinite(y)) and np.std(y) > .001
    return np.stack([x, y], axis=1)


def generate(rates=RATES):
    assert hashlib.sha256(VST.read_bytes()).hexdigest() == HASH
    DATA.mkdir(exist_ok=True)
    fx = pedalboard.load_plugin(str(VST.resolve()))
    fx.wow_flutter_on_off = fx.tone_on_off = False
    fx.tape_mode = "NR8"
    fx.oversampling_mode = "Linear Phase"
    teacher_path = DATA / "teacher.json"
    config = json.loads(teacher_path.read_text()) if teacher_path.exists() else {}
    for rate in rates:
        for ips in SPEEDS:
            fx.tape_speed = ips
            click = np.zeros(rate, dtype="f")
            click[10000] = .1
            lag = int(np.argmax(np.abs(fx(click, rate)))) - 10000
            assert abs(lag) < 64 and float(fx.tape_speed) == ips
            name = f"{rate}-{ips}"
            config[name] = dict(lag=lag, parameters={k: str(getattr(fx,k)) for k in fx.parameters})
            for split, seeds in dict(train=range(10), val=[100], test=[200]).items():
                pairs = [record(fx, excitation(seed, rate), rate, lag) for seed in seeds]
                np.save(DATA / f"{name}-{split}", np.stack(pairs))
            print(name, lag, flush=True)
    teacher_path.write_text(json.dumps(config, indent=2))


if __name__ == "__main__":
    cli = argparse.ArgumentParser()
    cli.add_argument("--hq", action="store_true", help="Generate 88.2 and 192 kHz oversampled pairs")
    args = cli.parse_args()
    generate([88200, 192000] if args.hq else RATES)
