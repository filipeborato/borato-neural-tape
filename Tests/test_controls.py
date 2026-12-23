"""Exercise both the VST3 parameter contract and the exported bias response."""
import argparse
import hashlib
import json
import re
import sys
from pathlib import Path

import numpy as np
from pedalboard import load_plugin

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/"ML"))
from calibrate_bias import features


def render(fx, x, rate, **values):
    for key, value in values.items():
        assert key in fx.parameters, key
        setattr(fx, key, value)
    y = fx(x, rate, buffer_size=128, reset=True)
    assert y.shape == x.shape and np.isfinite(y).all()
    return y


def coefficients():
    meta = json.loads(Path("validation/bias.json").read_text())
    payload = Path("Models/Bias.inc").read_text().encode()
    assert hashlib.sha256(payload).hexdigest() == meta["sha256"]
    numbers = re.findall(rb"([-+0-9.]+e[+-][0-9]+)f", payload)
    return np.array(numbers, dtype=np.float32).reshape(6, 5, 12)


def check_bias(fx, x, rate, speed, weights, baseline):
    fx.mix = 1.
    fx.tape_speed = speed
    mid = render(fx, x, rate, bias=.5)
    if baseline:
        old = render(baseline, x, rate, mix=1., tape_speed=speed)
        np.testing.assert_array_equal(mid, old)
    z = features(x)
    deltas = []
    for b in (0., .125, .25, .75, .875, 1.):
        y = render(fx, x, rate, bias=b)
        left = min(int(b*4), 3)
        f = b*4-left
        expected = z @ ((1-f)*weights[left] + f*weights[left+1])
        np.testing.assert_allclose(y-mid, expected, rtol=0, atol=2e-6)
        deltas.append(float(np.std(y-mid)))
    print(rate, speed, "bias RMS delta", deltas)
    assert min(deltas) > 1e-4
    np.testing.assert_allclose(render(fx, x, rate, mix=0.), x, atol=1e-6)


def check_panel(fx, x, rate):
    base = render(fx, x, rate, mix=1., bias=.5, tape_speed="7.5 IPS")
    for key, value in dict(input_db=6., drive_db=6., output_db=6., wow=.6,
                           flutter=.8, hiss=1., tape_speed="3.75 IPS").items():
        original = getattr(fx, key)
        wet = render(fx, x, rate, **{key: value})
        assert np.std(wet-base) > 1e-5, key
        setattr(fx, key, original)
    np.testing.assert_allclose(render(fx, x, rate, bypass=True), x, atol=1e-6)
    fx.bypass = False
    silence = render(fx, np.zeros_like(x), rate, bias=0.)
    assert np.max(np.abs(silence)) < 1e-5


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--build", type=Path, default=Path("build/cpu"))
    parser.add_argument("--baseline", type=Path, help="Optional original VST3 module for exact centre comparison")
    args = parser.parse_args()
    folder = args.build / "BoratoNT1_artefacts/Release/VST3"
    binary = next(p for p in folder.rglob("Borato NT-1.vst3") if p.is_file())
    plugin = load_plugin(str(binary.resolve()))
    baseline = load_plugin(str(args.baseline.resolve())) if args.baseline else None
    weights = iter(coefficients())
    for rate in (44100, 48000, 96000):
        t = np.arange(rate//4) / rate
        x = (.48*np.sin(2*np.pi*403*t) + .21*np.sin(2*np.pi*7397*t)).astype("f")
        for speed in ("3.75 IPS", "7.5 IPS"):
            check_bias(plugin, x, rate, speed, next(weights), baseline)
        check_panel(plugin, x, rate)
