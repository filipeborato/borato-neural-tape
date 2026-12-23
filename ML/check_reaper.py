from pathlib import Path
import json
import numpy as np
import soundfile as sf
import pedalboard

log = Path("validation/reaper.txt").read_text().splitlines()
path = Path(next(line[7:].split("<")[0] for line in log if line.startswith("binary ")))
assert path.resolve().is_relative_to(Path("build").resolve()) and path.name == "Borato NT-1.vst3"
fx = pedalboard.load_plugin(str(path.resolve()))
fx.mix = 1.
dry, rate = sf.read("validation/audio/dry.wav", dtype="float32")
wet, r = sf.read("build/host/nt1.wav", dtype="float32")
assert r == rate == 48000 and wet.shape == (len(dry),2)
y = fx(dry,rate,buffer_size=256)
metrics = dict(rate=r,frames=len(y),rms=float(np.std(wet)),peak=float(np.max(abs(wet))),
               dry_difference=float(np.max(abs(wet[:,0]-dry))),
               pedalboard_difference=float(np.max(abs(wet[:,0]-y))))
automated, ar = sf.read("build/host/automated.wav", dtype="float32")
assert automated.shape == wet.shape and ar == rate
metrics["bias"] = {}
for i, value in enumerate((.5, 0., 1.)):
    # Check the steady part of each plateau away from host automation and smoothing.
    section = slice(i*len(y)//3 + rate//4, (i+1)*len(y)//3 - rate//4)
    fx.bias = value
    predicted = fx(dry,rate,buffer_size=256)[section]
    delta = float(np.std(automated[section,0]-wet[section,0]))
    error = float(np.max(abs(automated[section]-predicted[:,None])))
    assert error < 1.e-4 and (delta < 1.e-5 if i == 0 else delta > 1.e-4)
    metrics["bias"][str(value)] = dict(delta_rms=delta, max_error=error)
sf.write("validation/audio/automated.wav",automated,rate,subtype="PCM_24")
print(metrics)
assert metrics["dry_difference"]>.01 and metrics["pedalboard_difference"]<1e-4
Path("validation/reaper.json").write_text(json.dumps(metrics,indent=2))
sf.write("validation/audio/reaper.wav",wet,rate,subtype="PCM_24")
