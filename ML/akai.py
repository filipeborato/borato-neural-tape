"""Local Maxell study using the verified archive prefix. Run from the repository root."""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import tarfile

import numpy as np
from scipy import signal
import soundfile as sf
import torch

import train
from datasets import align, pulses
from metrics import Losses

ROOT = Path.cwd()
WORK = ROOT / "build/v02"
RATE = 44100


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


def extract():
    from datasets import download
    raw = WORK / "raw"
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


def excerpts():
    # Input 2 repeats input 1. Hold out a distant section with no matching envelope.
    pairs, audit, signatures = {}, {}, []
    for i, (split, offset) in enumerate(zip(("train", "val", "test"), (0, 480, 120)), 1):
        x, y = [sf.read(WORK / f"raw/{role}_{i}_.wav", frames=45*RATE,
                        start=offset*RATE+lead, dtype="float32")[0]
                for role, lead in (("input", 0), ("target", 7056))]
        if x.shape != (45*RATE, 2) or y.shape != x.shape or not np.isfinite([x,y]).all():
            raise ValueError(split)
        signature = x[:,0].reshape(45,100,441).std(2)
        for other in signatures:
            if np.corrcoef(signature, other)[:45,45:].max() > .99:
                raise ValueError("Overlapping sources")
        signatures.append(signature)
        a, b = pulses(x[:,1],RATE), pulses(y[:,1],RATE)
        delays = b-a+7056
        pair = align(x,y,RATE).astype("f")
        if max(abs(pair).max(0)) >= 1 or np.corrcoef(pair.T)[0,1] < .75:
            raise ValueError("Clipped or misaligned capture")
        audit[split] = dict(start=offset, frames=len(pair), input_sha256=hashlib.sha256(x[:,0].tobytes()).hexdigest(),
                            aligned_sha256=hashlib.sha256(pair.tobytes()).hexdigest(),
                            peak=abs(pair).max(0).tolist(), dc=pair.mean(0).tolist(),
                            lag=[int(delays.min()),int(delays.max())], max_jump=int(abs(np.diff(delays)).max()),
                            before=timing(np.column_stack((x[:,0],y[:,0]))), after=timing(pair))
        pairs[split] = pair
    pinned = json.loads((ROOT/"validation/akai-alignment.json").read_text())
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


def run(pairs, rate, width, batch):
    divisor = math.gcd(rate,RATE)
    profile = f"maxell-{rate}"
    data = {k:signal.resample_poly(v,rate//divisor,RATE//divisor,axis=0) for k,v in pairs.items()}
    for split in ("train","val"):
        np.save(train.DATA / f"{profile}-{split}",data[split][None])
    steps = 4000 if rate >= 96000 else 3000
    initial = ROOT / f"build/runs/{rate}-7.5-{width}-mae-{steps}.pt"
    context = 64 if width == 16 else {88200:256,96000:384,192000:512}[rate]
    initial_hash = digest(initial)
    hashes = {k:hashlib.sha256(data[k].tobytes()).hexdigest() for k in ("train","val")}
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
    winner = min(runs,key=lambda r:r["validation"]["combined"])["name"]
    scores = evaluate(data,width,models,context)
    val = scores["val"]
    approved = val[winner]["esr"] < min(.15,val["chow"]["esr"])
    summary = dict(rate=rate, hidden=width, selected=winner, passed=approved, scores=scores,
                   checkpoint_sha256=digest(models[winner]), initial_sha256=digest(initial),
                   torch=str(torch.__version__), numpy=np.__version__)
    Path(f"result-{rate}-{width}.json").write_text(json.dumps(summary,indent=2))
    print(winner, approved, {k:v["esr"] for k,v in val.items()}, flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--batch",type=int,default=48)
    args = parser.parse_args()
    torch.set_num_threads(2)
    (WORK/"build/pairs").mkdir(parents=True,exist_ok=True)
    (WORK/"validation").mkdir(exist_ok=True)
    if not all((WORK/f"raw/{role}_{i}_.wav").exists() for role in ("input","target") for i in (1,2,3)):
        extract()
    os.chdir(WORK)
    train.RUNS.mkdir(exist_ok=True)
    data = excerpts()
    for width,rates in [(16,[44100,48000,96000]),(32,[88200,96000,192000])]:
        for rate in rates:
            run(data,rate,width,args.batch)
