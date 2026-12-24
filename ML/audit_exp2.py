"""Measure the published delayed/noisy examples separately from the dry RNN."""
import json
from pathlib import Path

import numpy as np
import soundfile as sf
from scipy.signal import correlate

results = {}
for wav in sorted(Path("build/research/results").glob("EXP2*/**/predictions/*_input.wav")):
    ref = next(p for p in wav.parent.glob(wav.stem.split("_")[0]+"_*wav") if "Supervised_1" in p.name)
    prediction = Path("build/reproduction") / ("EXP2"+wav.name)
    x, sr = sf.read(prediction)
    y, rate = sf.read(ref)
    assert x.ndim == y.ndim == 1 and sr == rate and sf.info(wav).channels == 1
    lag = int(np.argmax(correlate(y,x))-len(x)+1)
    report = dict(reference=ref.name, frames=[len(x),len(y)], lag=lag,
                  rms=[float(np.std(x)),float(np.std(y))], windows=[])
    for pos in range(16384,min(len(x),len(y))-16384,16384):
        a = x[pos:pos+8192]
        b = y[pos+lag-256:pos+lag+8192+256]
        peak = int(correlate(b,a,mode="valid").argmax())
        r = np.corrcoef(a,b[peak:peak+8192])[0,1]
        report["windows"].append([lag+peak-256,round(float(r),5)])
    results[wav.name] = report
    print(wav.name,lag, np.min(report["windows"],axis=0),np.max(report["windows"],axis=0))
Path("validation/exp2-alignment.json").write_text(json.dumps(results,indent=2))
