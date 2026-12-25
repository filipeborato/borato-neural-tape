"""Exercise both the VST3 parameter contract and the exported bias response."""
import argparse
import hashlib
import json
import re
import sys
from pathlib import Path

import numpy as np
from scipy import signal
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


def edit_component(fx, change):
    # JUCE stores the non-automatable choices inside the VST3 component state.
    alphabet = b".ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+"
    state = fx.raw_state
    entry = re.search(b"<IComponent>(.+?)</IComponent>", state)[1]
    size, encoded = entry.split(b".", 1)
    value = sum(alphabet.index(c) << (6*i) for i,c in enumerate(encoded))
    component = value.to_bytes(int(size), "little")
    assert b'version="7"' in component
    def resize(data, delta):
        return data[:4] + (int.from_bytes(data[4:8],"little")+delta).to_bytes(4,"little") + data[8:]
    changed = change(component)
    component = resize(changed, len(changed)-len(component))
    bits = int.from_bytes(component,"little")
    body = bytes(alphabet[(bits>>i)&63] for i in range(0,len(component)*8,6))
    new = str(len(component)).encode()+b"."+body
    fx.raw_state = resize(state.replace(entry,new),len(new)-len(entry))


def select_akai(fx):
    def change(component):
        assert b'modelFamily="virtual-tape"' in component
        return component.replace(b"virtual-tape",b"akai-4000d").replace(b"nt1-chow-",b"nt1-akai-")
    edit_component(fx, change)


def seed_transport(fx, seed):
    edit_component(fx, lambda c: re.sub(rb'transportSeed="\d+"', b'transportSeed="%d"' % seed, c))


def demodulate(y, rate, hz):
    """Level and speed error of a tone, both at rate/100."""
    t = np.arange(len(y))/rate
    base = signal.resample_poly(y*np.exp(-2j*np.pi*hz*t), 1, 100, window=("kaiser", 8.))[rate//200:-rate//200]
    return np.abs(base), np.diff(np.unwrap(np.angle(base)))*rate/100/(2*np.pi*hz)


def check_transport(fx, rate):
    """Wow and Flutter must follow the recorder, not the DSP formula."""
    recorder = json.loads(Path("validation/akai-transport.json").read_text())
    neutral = dict(input_db=0., drive_db=0., bias=.5, output_db=0., hiss=0., quality="STD")
    seed_transport(fx, 2024)
    if rate == 44100:
        x = (.05*np.sin(2*np.pi*3150*np.arange(240*rate)/rate)).astype("f")
        for ips in ("3.75", "7.5"):
            y = render(fx, x, rate, mix=1., wow=.5, flutter=.5, tape_speed=ips+" IPS", **neutral)
            speed = demodulate(y, rate, 3150)[1]
            f, power = signal.welch(speed, rate/100, "hann", 1<<13)
            actual = [100*np.sqrt(power[(f>=a)&(f<b)].sum()*f[1]) for a, b in recorder["bands_hz"]]
            error = 20*np.log10(np.divide(actual, recorder[ips]["check_bands"]))
            print(ips, "transport band error dB", error.round(1))
            assert np.max(abs(error)) < 4, (ips, error)
    # Neither Mix nor the interpolator may turn motion into level changes.
    for hz in (1000, 10000, 15000):
        x = (.05*np.sin(2*np.pi*hz*np.arange(3*rate)/rate)).astype("f")
        for mix in (.1, .5, 1.):
            level = 20*np.log10(demodulate(render(fx, x, rate, mix=mix, wow=.5, flutter=.5, **neutral), rate, hz)[0])
            assert np.ptp(level) < .5, (rate, hz, mix, np.ptp(level))
    x = np.random.default_rng(3).normal(0, .05, rate).astype("f")
    dry = render(fx, x, rate, mix=0., wow=1., flutter=1., **neutral)
    np.testing.assert_allclose(dry, x, atol=1e-6)
    first = render(fx, x, rate, mix=1., **neutral)
    np.testing.assert_array_equal(render(fx, x, rate), first)
    seed_transport(fx, 7)
    assert np.std(render(fx, x, rate)-first) > .001
    seed_transport(fx, 2024)
    np.testing.assert_array_equal(render(fx, x, rate), first)
    fx.wow = fx.flutter = 0.


def tone(fx, rate, hz, level, bias):
    x = (level*np.sin(2*np.pi*hz*np.arange(rate//2)/rate)).astype("f")
    # A whole number of cycles over the settled half keeps the harmonics on exact bins.
    settled = render(fx, x, rate, bias=bias)[-rate//4:]
    spectrum = np.abs(np.fft.rfft(settled))
    return spectrum[hz//4], spectrum[3*hz//4] if 3*hz < rate//2 else 0.


def check_akai_bias(fx, rate):
    """Compare the knob with the published tape curves, not with the DSP formula."""
    curves = json.loads(Path("validation/akai-bias-curves.json").read_text())
    centre = curves["bias_db"].index(0)
    for hz, key in ((400,"sensitivity_400hz_db"), (10000,"sensitivity_10khz_db")):
        reference = tone(fx, rate, hz, .02, .5)[0]
        for index in (0, 3, 7, 10):
            change = 20*np.log10(tone(fx, rate, hz, .02, index/10)[0]/reference)
            expected = curves[key][index]-curves[key][centre]
            assert abs(change-expected) < 1., (rate, hz, index, change, expected)
    # Under-bias must add the published third harmonic to whatever each pack captured.
    clean, dirty = (np.divide(*tone(fx, rate, 400, .4, b)[::-1]) for b in (.5, 0.))
    expected = np.hypot(clean, 10**(curves["harmonic_distortion_db"][0]/20))
    assert dirty > 1.5*clean and abs(20*np.log10(dirty/expected)) < 4, (rate, clean, dirty)
    fx.bias = .5


def check_akai_tone(fx, rate, tape):
    """Each Akai tape must follow its captured response, including treble that ESR barely sees."""
    curve = json.loads(Path(f"validation/akai-{tape}-response.json").read_text())
    for hz in (400, 1000, 3000, 6000, 10000, 18000):
        gain = 20*np.log10(tone(fx, rate, hz, .03, .5)[0]*8/rate/.03)
        if hz > 12000:
            assert gain < 3, (rate, hz, gain)
        else:
            expected = np.interp(np.log(hz), np.log(curve["hz"]), curve["gain_db"])
            assert abs(gain-expected) < 2, (rate, hz, gain, expected)


def check_bias_direction(fx, rate):
    """Turning Bias left must never leave the current model darker than turning it right."""
    for level in (.05, .25):
        assert tone(fx, rate, 8000, level, 0.)[0] > tone(fx, rate, 8000, level, 1.)[0], (rate, level)
    fx.bias = .5


def check_family(fx, rate):
    x = np.random.default_rng(18).normal(0,.08,8192).astype("f")
    for quality in ("STD","HQ"):
        chow = render(fx, x, rate, mix=1., quality=quality, bias=.5, tape_speed="7.5 IPS")
        original = fx.raw_state
        select_akai(fx)
        akai = render(fx,x,rate)
        assert np.std(akai-chow) > .001 and np.std(akai) > .01
        fx.tape_speed = "3.75 IPS"
        check_akai_tone(fx, rate, "scotch")
        fx.tape_speed = "7.5 IPS"
        check_akai_tone(fx, rate, "maxell")
        check_akai_bias(fx, rate)
        check_bias_direction(fx, rate)
        if quality == "STD":
            for ips in ("3.75", "7.5"):
                path = Path(f"Tests/Vectors/nt1-akai-{rate}-{ips}.test")
                source, expected = np.fromfile(path,dtype="<f4").reshape(2,4,2048)
                actual = render(fx,source[2],rate,tape_speed=ips+" IPS")
                np.testing.assert_allclose(actual[1024:],expected[2,1024:]-expected[0,-1],atol=5e-5,rtol=0)
        saved = fx.raw_state
        slow = render(fx,x,rate,tape_speed="3.75 IPS")
        assert np.std(slow-akai) > .001 and np.std(slow-x) > .001
        fx.raw_state = saved
        np.testing.assert_allclose(render(fx,x,rate),akai,atol=2e-6)
        fx.raw_state = original
        np.testing.assert_allclose(render(fx,x,rate),chow,atol=2e-6)
    fx.quality = "STD"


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
        # The knob runs against the teacher's bias control.
        y = render(fx, x, rate, bias=1-b)
        left = min(int(b*4), 3)
        f = b*4-left
        expected = z @ ((1-f)*weights[left] + f*weights[left+1])
        np.testing.assert_allclose(y-mid, expected, rtol=0, atol=2e-6)
        deltas.append(float(np.std(y-mid)))
    check_bias_direction(fx, rate)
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
        if baseline:
            for speed in ("3.75 IPS","7.5 IPS"):
                settings = dict(quality="HQ",tape_speed=speed,bias=.5,mix=1.)
                np.testing.assert_array_equal(render(plugin,x,rate,**settings),render(baseline,x,rate,**settings))
            plugin.quality = baseline.quality = "STD"
        check_panel(plugin, x, rate)
        check_transport(plugin, rate)
        check_family(plugin, rate)
