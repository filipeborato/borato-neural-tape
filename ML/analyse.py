"""Black-box measurements of the built VST3 with Pedalboard."""
import json
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np
import pedalboard
import soundfile as sf
from scipy import signal

from teacher import DATA, RATES, SPEEDS

OUT = Path("validation/audio")
OUT.mkdir(exist_ok=True)
vst = next(p for p in Path("build/BoratoNT1_artefacts/Release/VST3").rglob("*.vst3") if p.is_file())
fx = pedalboard.load_plugin(str(vst.resolve()))
fx.mix = 1


def render(x, rate, block=256):
    y = fx(x.astype("f"),rate,buffer_size=block)
    assert y.shape == x.shape and np.isfinite(y).all()
    return y


def db(x):
    return 20*np.log10(np.maximum(x,1e-12))


def measure(rate, speed):
    fx.tape_speed = f"{speed} IPS"
    t = np.arange(rate*2)/rate
    impulse = np.zeros_like(t)
    impulse[0] = .1
    response = render(impulse,rate)
    assert np.argmax(abs(response)) == 0 and np.max(abs(response[-rate//2:])) < 1e-5
    tone = lambda f: np.sin(2*np.pi*f*t)
    def magnitude(x):
        return abs(np.fft.rfft(render(x,rate)[-rate:]))*2/rate
    spec = magnitude(.5*tone(997))
    fundamental = spec[997]
    harmonics = spec[2*997:21*997:997]
    residual = spec.copy()
    residual[[0,997]] = 0
    im = magnitude(.25*(tone(1000)+tone(1300)))
    hi = 17*rate//100-3
    folded = magnitude(.65*tone(hi))
    paired = np.load(DATA/f"{rate}-{speed}-test.npy")[0]
    pred = render(paired[:,0],rate,64)
    other = render(paired[:,0],rate,1024)
    assert np.max(abs(pred-other)) < 1e-5
    y = paired[:,1]
    return dict(peak_sample=int(np.argmax(abs(response))), tail=float(np.max(abs(response[-rate//2:]))),
                thd_db=db(np.linalg.norm(harmonics)/fundamental),thdn_db=db(np.linalg.norm(residual)/fundamental),
                im3_dbc=db(im[700]/im[1000]),folded_third_dbc=db(folded[rate-3*hi]/folded[hi]),
                gain_db=[db(magnitude(a*tone(997))[997]/a) for a in [.01,.1,.5,1.]],
                esr=float(np.sum((y-pred)**2)/np.sum(y*y)), partition_max=float(np.max(abs(pred-other))))


def programme(rate):
    t = np.arange(2*rate)/rate
    rng = np.random.default_rng(4999)
    pink = np.fft.irfft(np.fft.rfft(rng.normal(size=t.size))/np.sqrt(np.arange(rate+1)+1))
    kick = np.mod(t,.5)
    bass = np.repeat([55,82.4,73.4,49],rate//2)
    phi = 2*np.pi*np.cumsum(bass)/rate
    synth = .19*signal.sawtooth(phi,.6)+.1*np.sin(3*phi)
    drums = .42*np.exp(-16*kick)*np.sin(2*np.pi*kick*(46+75*np.exp(-28*kick)))
    clicks = signal.lfilter([1],[1,-1.91,.95],rng.normal(size=t.size)*(rng.random(t.size)<.001))
    return np.concatenate([.55*t*np.sin(2*np.pi*230*t),.3*signal.chirp(t,25,2,19000,method="logarithmic"),
                           6*pink, synth+drums,.07*clicks]).astype("f")


if __name__ == "__main__":
    results = {}
    for rate in RATES:
        for speed in SPEEDS:
            key = f"{rate}-{speed}"
            results[key] = measure(rate,speed)
            print(key, results[key],flush=True)
    (OUT/"metrics.json").write_text(json.dumps(results,indent=2,default=float))
    rate = 48000
    fx.tape_speed = "7.5 IPS"
    x = programme(rate)
    wet = render(x,rate)
    assert not np.allclose(x,wet)
    for k,data in [("dry",x),("nt1",wet)]:
        sf.write(OUT/f"{k}.wav",data*.45,rate,subtype="PCM_24")
    paired = np.load(DATA/"48000-7.5-test.npy")[0]
    for k,data in [("source",paired[:,0]),("teacher",paired[:,1]),("prediction",render(paired[:,0],rate))]:
        sf.write(OUT/f"{k}.wav",data*.45,rate,subtype="PCM_24")
    fig, axes = plt.subplots(2,2,figsize=(11,7),layout="constrained")
    axes[0,0].plot(x[90000:90210],wet[90000:90210])
    axes[0,0].set(title="Laço dinâmico a 230 Hz",xlabel="Entrada",ylabel="Saída")
    for label,data in [("CHOWTape",paired[:,1]),("NT-1",render(paired[:,0],rate))]:
        f,p = signal.welch(data,rate,nperseg=4096)
        axes[0,1].semilogx(f[2:],db(np.sqrt(p[2:])),label=label)
    axes[0,1].set(title="Fonte reservada",xlabel="Hz",ylabel="dB/√Hz")
    axes[0,1].legend()
    impulse = np.zeros(4096)
    impulse[0] = .1
    for speed in SPEEDS:
        fx.tape_speed = f"{speed} IPS"
        response = render(impulse,rate)
        axes[1,0].plot(response[:45],label=f"{speed} IPS")
        axes[1,1].semilogx(np.fft.rfftfreq(len(response),1/rate)[2:],db(abs(np.fft.rfft(response)[2:])/.1))
    axes[1,0].set(title="Impulso",xlabel="Amostras")
    axes[1,0].legend()
    axes[1,1].set(title="Resposta a impulso de −20 dBFS",xlabel="Hz",ylabel="dB")
    fig.savefig(OUT/"analysis.png",dpi=140)
