import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"ML"))

import numpy as np
from datasets import align, pulses

rate = 48000
ticks = np.arange(300,47000,480)
recorded = ticks + 711 + np.rint(7*np.sin(ticks/12000)).astype(int)
x = np.zeros((rate,2))
y = x.copy()
x[ticks,1] = 1
y[recorded,1] = .3
y[recorded[21],1] = 0
x[:,0] = np.sin(np.arange(rate)*.02)
y[:,0] = .6*np.interp(np.interp(np.arange(rate),recorded,ticks),np.arange(rate),x[:,0])
pair = align(x,y,rate)
assert np.max(abs(.6*pair[:,0]-pair[:,1])) < .013
y[recorded[22],1] = 0
try:
    pulses(y[:,1],rate)
except ValueError:
    pass
else:
    raise AssertionError("Unrecoverable clock gaps must fail closed")

import io
import tarfile
from tempfile import TemporaryDirectory
import soundfile as sf
from datasets import prepare

with TemporaryDirectory() as tmp:
    root = Path(tmp)
    archive = root / "test.tar.gz"
    for failure in ("none", "missing", "duplicate", "channels", "truncated"):
        with tarfile.open(archive, "w:gz") as tar:
            for i, split in enumerate(("train", "train", "val", "test")):
                rng = np.random.default_rng(0 if failure == "duplicate" else i)
                data = x.copy()
                data[:, 0] = rng.normal(size=rate)*.05
                for role in ("input", "target"):
                    if failure == "missing" and i == 1 and role == "target":
                        continue
                    stream = io.BytesIO()
                    wav = data[:rate-100*i] if role == "input" else data
                    if failure == "channels":
                        wav = wav[:, 0]
                    sf.write(stream, wav, rate, format="WAV")
                    member = tarfile.TarInfo(f"fixture/{split}/{role}_{i}_.wav")
                    member.size = stream.tell() - (128 if failure == "truncated" else 0)
                    stream.seek(0)
                    tar.addfile(member, stream)
        try:
            result = prepare(archive, "fixture", rate, 1, output=root)
        except ValueError:
            assert failure != "none"
        else:
            assert failure == "none"
            assert result["train"]["pairs"] == 2 and result["train"]["seconds"] > 1.8
