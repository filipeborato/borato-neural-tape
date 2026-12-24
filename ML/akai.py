"""Akai study per tape. Maxell uses the verified archive prefix, Scotch the full archive. Run from the root."""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import shutil
import tarfile

import numpy as np
from scipy import signal
import soundfile as sf
import torch

import train
from packs import parity_input
from datasets import align, pulses
from metrics import Losses

ROOT = Path.cwd()
RATE = 44100
# The record-to-play head gap takes twice as long at half the speed.
TAPES = {"maxell": dict(ips=7.5, lead=7056, tone=False, work=ROOT/"build/v02", pinned="akai-alignment.json"),
         "scotch": dict(ips=3.75, lead=14112, tone=True, work=ROOT/"build/v02/scotch", pinned="akai-scotch-alignment.json")}


def digest(path):
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def timing(data):
    lags, correlation = [], []
    for x, y in data[:44*RATE].reshape(-1, RATE, 2).transpose(0, 2, 1):
        c = signal.correlate(y, x, mode="full")
        lags.append(int(c.argmax()-len(x)+1))
        correlation.append(float(np.corrcoef(x, y)[0, 1]))
    return dict(lag_range=[min(lags), max(lags)], median_correlation=float(np.median(correlation)))


def extract_scotch(raw):
    """Stream the verified full archive once, keeping the three pairs used by the study."""
    from datasets import DIGEST
    raw.mkdir(parents=True, exist_ok=True)
    path = ROOT / "build/v02/full/AKAI-full.tar"
    with path.open("rb") as f:
        if hashlib.file_digest(f, "md5").hexdigest() != DIGEST["AKAI"]:
            raise ValueError("Archive checksum mismatch")
    with tarfile.open(path, "r|*", bufsize=2**20) as archive:
        for member in archive:
            name = Path(member.name).name
            if (member.name.startswith("ReelToReel_Dataset_MiniPulse100_AKAI_IPS[3.75]_SCOTCH/")
                    and name.endswith(".wav") and "_0_" not in name):
                with (raw/name).open("wb") as f:
                    shutil.copyfileobj(archive.extractfile(member), f, 2**20)


def extract(raw):
    from datasets import download
    raw.mkdir(exist_ok=True)
    with tarfile.open(download("AKAI",True),"r|gz",bufsize=2**20) as archive:
        for member in archive:
            name = Path(member.name).name
            if not name.endswith(".wav"):
                continue
            if not member.name.startswith("ReelToReel_Dataset_MiniPulse100_AKAI_IPS[7.5]_MAXELL/"):
                raise ValueError("Unexpected capture")
            with (raw/name).open("wb") as f:
                # Only complete windows within the verified prefix are needed.
                source = archive.extractfile(member)
                remaining = 8*RATE*{"1":46,"2":526,"3":166}[name.split("_")[1]]+1024
                while remaining:
                    data = source.read(min(remaining,2**20))
                    if not data:
                        raise ValueError("Incomplete audio window")
                    f.write(data)
                    remaining -= len(data)
            if name == "target_1_.wav":
                return
    raise ValueError("Incomplete prefix")


def excerpts(raw, lead, pinned):
    # Input 2 repeats input 1. Hold out a distant section with no matching envelope.
    pairs, audit, signatures = {}, {}, []
    for i, (split, offset) in enumerate(zip(("train", "val", "test"), (0, 480, 120)), 1):
        x, y = [sf.read(raw / f"{role}_{i}_.wav", frames=45*RATE,
                        start=offset*RATE+shift, dtype="float32")[0]
                for role, shift in (("input", 0), ("target", lead))]
        if x.shape != (45*RATE, 2) or y.shape != x.shape or not np.isfinite([x,y]).all():
            raise ValueError(split)
        signature = x[:,0].reshape(45,100,441).std(2)
        for other in signatures:
            if np.corrcoef(signature, other)[:45,45:].max() > .99:
                raise ValueError("Overlapping sources")
        signatures.append(signature)
        a, b = pulses(x[:,1],RATE), pulses(y[:,1],RATE)
        count = min(len(a),len(b))
        delays = b[:count]-a[:count]+lead
        pair = align(x,y,RATE).astype("f")
        if max(abs(pair).max(0)) >= 1 or np.corrcoef(pair.T)[0,1] < .75:
            raise ValueError("Clipped or misaligned capture")
        audit[split] = dict(start=offset, frames=len(pair), input_sha256=hashlib.sha256(x[:,0].tobytes()).hexdigest(),
                            aligned_sha256=hashlib.sha256(pair.tobytes()).hexdigest(),
                            peak=abs(pair).max(0).tolist(), dc=pair.mean(0).tolist(),
                            lag=[int(delays.min()),int(delays.max())], max_jump=int(abs(np.diff(delays)).max()),
                            before=timing(np.column_stack((x[:,0],y[:,0]))), after=timing(pair))
        pairs[split] = pair
    pinned = ROOT / "validation" / pinned
    pinned = json.loads(pinned.read_text())
    for split, record in audit.items():
        if record["aligned_sha256"] != pinned[split]["aligned_sha256"]:
            raise ValueError(f"Unexpected aligned data for {split}")
    Path("audit.json").write_text(json.dumps(audit, indent=2))
    return pairs


@torch.no_grad()
def evaluate(pairs, width, models, context):
    losses = Losses("cpu")
    x, y = pairs["train"].T
    matrix = np.lib.stride_tricks.sliding_window_view(x,32)[::11].astype(float)
    fir = np.linalg.lstsq(matrix, y[31::11], rcond=1e-4)[0][::-1]
    result = {}
    for split in ("val", "test"):
        # Identical contexts, windows and levels for every candidate.
        sample = pairs[split][:128*2048].reshape(128,2048,2)
        x, y = torch.from_numpy(sample).unbind(-1)
        outputs = {"fir32": torch.tensor(signal.lfilter(fir,1,x.numpy(),axis=1),dtype=x.dtype)}
        for label, path in models.items():
            model = train.TapeGRU(width)
            model.load_state_dict(torch.load(path,map_location="cpu",weights_only=True))
            outputs[label] = model(x)[0]
        ref = y[:,context:]
        peaks = ref.abs() > ref.abs().quantile(.95)
        result[split] = {}
        for label, out in outputs.items():
            pred = out[:,context:]
            m = losses.report(pred,ref)
            m["gain_db"] = float(20*torch.log10(pred.norm()/ref.norm()))
            m["peak_mae"] = float((pred-ref).abs()[peaks].mean())
            attack = ref.diff().abs()
            m["transient_mae"] = float((pred-ref)[:,1:].abs()[attack>attack.quantile(.95)].mean())
            m["level_gain_db"] = []
            for idx in x[:,context:].square().mean(1).argsort().chunk(3):
                m["level_gain_db"].append(float(20*torch.log10(pred[idx].norm()/ref[idx].norm())))
            result[split][label] = m
    return result


@torch.no_grad()
def rounding_error(path, width):
    """Largest float32 versus float64 difference on the excitation used by the C++ parity check."""
    model = train.TapeGRU(width)
    model.load_state_dict(torch.load(path,map_location="cpu",weights_only=True))
    x = parity_input()
    single = model(x)[0].double()
    return float((model.double()(x.double())[0]-single).abs().max())


def minimum_phase(log_magnitude, size):
    c = np.fft.irfft(log_magnitude,size)
    c[1:size//2] *= 2
    c[size//2+1:] = 0
    return np.fft.irfft(np.exp(np.fft.rfft(c)),size)


def linear_path(pair):
    """Measured linear response of the capture, and how early its target is.

    The input has almost no energy above 12 kHz, so a waveform loss alone leaves the treble free. A target
    that leads the input also pushes a causal model to boost it. Fit both on Train only.
    """
    pair = pair.astype(float)
    size = 4096
    f, power = signal.welch(pair[:,0],RATE,nperseg=size)
    cross = signal.csd(pair[:,0],pair[:,1],RATE,nperseg=size)[1]
    weight = signal.coherence(pair[:,0],pair[:,1],RATE,nperseg=size)[1]
    hz = np.geomspace(40,12000,60)
    bands = [(f > q/1.15) & (f < q*1.15) for q in hz]
    log = np.log(abs(cross)/power)
    log = np.array([np.average(log[k],weights=weight[k]) for k in bands])
    phase = np.angle(np.fft.rfft(minimum_phase(np.interp(np.log(np.maximum(f,1)),np.log(hz),log),size)))
    k = (f > 500) & (f < 8000)
    delays = np.linspace(-30,30,6001)/RATE
    match = [(cross[k]*np.exp(1j*(2*np.pi*f[k]*d-phase[k]))).real.sum() for d in delays]
    return float(-delays[np.argmax(match)]), hz, log


def delay(x, seconds):
    size = len(x)+4096
    turn = np.exp(-2j*np.pi*np.fft.rfftfreq(size,1/RATE)*seconds)
    return np.fft.irfft(np.fft.rfft(x,size)*turn,size)[:len(x)].astype("f4")


def with_noise(pair, rate, hz, log):
    """Copy of Train plus weak noise passed through the measured response, to teach the treble.

    Above 12 kHz the capture holds no usable signal. A 12 dB/octave roll-off is assumed there.
    """
    size = 16384
    f = np.maximum(np.fft.rfftfreq(size,1/rate),1)
    curve = np.interp(np.log(f),np.log(hz),log)-np.log(10)/20*12*np.maximum(0,np.log2(f/hz[-1]))
    rng = np.random.default_rng(7)
    block = rate//10
    level = .04*10**rng.uniform(-1.5,0,len(pair)//block+1)
    noise = rng.normal(size=len(pair))*np.repeat(level,block)[:len(pair)]
    # The music already covers the lows. Extra noise there costs waveform accuracy.
    noise = signal.sosfilt(signal.butter(4,1500,"high",fs=rate,output="sos"),noise)
    heard = signal.fftconvolve(noise,minimum_phase(curve,size)[:512])[:len(pair)]
    return np.stack((pair,pair+np.column_stack((noise,heard)))).astype("f4")


@torch.no_grad()
def tone_error(path, width, rate, hz, log):
    """Largest gain difference in dB from the measured response, 300 Hz to 12 kHz."""
    model = train.TapeGRU(width)
    model.load_state_dict(torch.load(path,map_location="cpu",weights_only=True))
    test = np.geomspace(300,12000,12)
    t = np.arange(rate//10)/rate
    wave = np.exp(2j*np.pi*test[:,None]*t)
    y = model(torch.from_numpy((.03*wave.imag).astype("f4")))[0].numpy()
    half = len(t)//2
    gain = abs((y*wave.conj())[:,half:].mean(1))*2/.03
    return float(abs(20*np.log10(gain)-20/np.log(10)*np.interp(np.log(test),np.log(hz),log)).max())


def run(pairs, rate, width, batch, tape, ips, response=None):
    divisor = math.gcd(rate,RATE)
    profile = f"{tape}-{rate}"
    data = {k:signal.resample_poly(v,rate//divisor,RATE//divisor,axis=0) for k,v in pairs.items()}
    values = {k:data[k][None] for k in ("train","val")}
    if response:
        values["train"] = with_noise(data["train"],rate,*response)
    for split, value in values.items():
        np.save(train.DATA / f"{profile}-{split}",value)
    steps = 4000 if rate >= 96000 else 3000
    initial = ROOT / f"build/runs/{rate}-{ips}-{width}-mae-{steps}.pt"
    context = 64 if width == 16 else {88200:256,96000:384,192000:512}[rate]
    initial_hash = digest(initial)
    hashes = {k:hashlib.sha256(v.tobytes()).hexdigest() for k,v in values.items()}
    models = {"chow": initial}
    runs = []
    for seed in (19, 41):
        for init in (None,initial):
            name = f"{profile}-{width}-mae-{steps}-{seed}-{'transfer' if init else 'scratch'}"
            report = Path(f"validation/{name}.json")
            path = train.RUNS / (name+".pt")
            config = dict(data=hashes, initial_sha256=initial_hash if init else None, context=context,
                          seed=seed, batch_size=batch, steps=steps, hidden=width, objective="mae")
            if report.exists() and path.exists():
                r = json.loads(report.read_text())
                if r.get("config") != config or r.get("checkpoint_sha256") != digest(path):
                    raise ValueError(f"Unverified checkpoint or changed settings for {name}")
            else:
                r = train.train(profile,width,"mae",steps,context,seed=seed,initial=init,
                                batch_size=batch,final_test=False)
                r.update(config=config,checkpoint_sha256=digest(path))
                report.write_text(json.dumps(r,indent=2))
            models[name] = path
            runs.append(r)
    # A model that amplifies float32 rounding cannot meet the C++ parity limit, whatever its score.
    rounding = {r["name"]:rounding_error(models[r["name"]],width) for r in runs}
    tone = {r["name"]:tone_error(models[r["name"]],width,rate,*response) for r in runs} if response else {}
    stable = [r for r in runs if rounding[r["name"]] < 5e-5 and tone.get(r["name"],0) < 2]
    if not stable:
        raise ValueError(f"No acceptable model for {profile}-{width}: {rounding} {tone}")
    winner = min(stable,key=lambda r:r["validation"]["combined"])["name"]
    scores = evaluate(data,width,models,context)
    val = scores["val"]
    approved = val[winner]["esr"] < min(.15,val["chow"]["esr"])
    summary = dict(tape=tape, ips=ips, rate=rate, hidden=width, selected=winner, passed=approved, scores=scores, rounding=rounding, tone_error_db=tone,
                   checkpoint_sha256=digest(models[winner]), initial_sha256=digest(initial),
                   torch=str(torch.__version__), numpy=np.__version__)
    Path(f"result-{rate}-{width}.json").write_text(json.dumps(summary,indent=2))
    print(winner, approved, {k:v["esr"] for k,v in val.items()}, flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--batch",type=int,default=48)
    parser.add_argument("--tape",choices=TAPES,default="maxell")
    args = parser.parse_args()
    ips, lead, WORK, pinned = (TAPES[args.tape][k] for k in ("ips","lead","work","pinned"))
    raw = WORK / "raw"
    torch.set_num_threads(2)
    (WORK/"build/pairs").mkdir(parents=True,exist_ok=True)
    (WORK/"validation").mkdir(exist_ok=True)
    if not all((raw/f"{role}_{i}_.wav").exists() for role in ("input","target") for i in (1,2,3)):
        (extract if args.tape == "maxell" else extract_scotch)(raw)
    os.chdir(WORK)
    train.RUNS.mkdir(exist_ok=True)
    data = excerpts(raw, lead, pinned)
    response = None
    if TAPES[args.tape]["tone"]:
        early, *response = linear_path(data["train"])
        for pair in data.values():
            pair[:,1] = delay(pair[:,1],early)
        path = ROOT / f"validation/akai-{args.tape}-response.json"
        path.write_text(json.dumps(dict(source="Train excerpt, coherence-weighted", target_early_ms=early*1e3,
                                        hz=[round(q,1) for q in response[0]],
                                        gain_db=[round(20/np.log(10)*g,2) for g in response[1]]),indent=2))
    for width,rates in [(16,[44100,48000,96000]),(32,[88200,96000,192000])]:
        for rate in rates:
            run(data,rate,width,args.batch,args.tape,ips,response)
