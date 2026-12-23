"""Run the authors' unmodified RNN.predict on their repository experiment WAVs."""
import hashlib
import json
import subprocess
import sys
from pathlib import Path

import numpy as np
import soundfile as sf
import torch

ROOT = Path("build/research").resolve()
REV = "228b6e366d0d895e7562a3035fdbd5ff816c442f"
assert subprocess.check_output(["git", "-C", ROOT, "rev-parse", "HEAD"], text=True).strip() == REV
sys.path.insert(0, str(ROOT / "code"))
from model import RNN

device = "cuda" if torch.cuda.is_available() else "cpu"
torch.set_num_threads(1)
out = Path("build/reproduction")
out.mkdir(exist_ok=True)
report = {"revision": REV, "torch": torch.__version__, "device": device, "experiments": {}}

def esr(x, y):
    return float(np.sum((x-y)**2) / max(1e-12, y @ y))

with torch.inference_mode():
    for name, dataset in [("EXP1A", "CHOWTAPE]"), ("EXP2", "MAXELL]")]:
        best = next(p for p in (ROOT / "weights").glob("GRU*BEST")
                    if "DCPreESR" in p.name and dataset in p.name)
        choice = best.read_text().strip()
        weights = best.with_name(choice) / "best.pth"
        model = RNN(hidden_size=64).to(device).eval()
        model.load_state_dict(torch.load(weights, map_location=device, weights_only=True))
        results = {}
        for wav in sorted((ROOT / "results").glob(name + "*/**/predictions/*_input.wav")):
            x, rate = sf.read(wav, dtype="float32")
            ref = next(p for p in wav.parent.glob(wav.stem.split("_")[0]+"_*wav")
                       if "supervised-I" in p.name or "Supervised_1" in p.name)
            y, sr = sf.read(ref, dtype="float32")
            assert sr == rate and x.ndim == 1
            pred = model.predict(torch.from_numpy(x).to(device)[None,None])[0,0].cpu().numpy()
            sf.write(out / (name + wav.name), pred, rate, subtype="FLOAT")
            n = min(len(pred), len(y))
            results[wav.name] = dict(rate=rate, frames=n, esr=esr(pred[:n], y[:n]),
                                     correlation=float(np.corrcoef(pred[:n], y[:n])[0,1]))
        assert results
        report["experiments"][name] = dict(checkpoint=choice, sha256=hashlib.sha256(weights.read_bytes()).hexdigest(),
                                            examples=results)
        print(name, results, flush=True)
Path("validation/reproduction.json").write_text(json.dumps(report, indent=2))
