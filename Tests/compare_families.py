"""Level-matched local listening copies from the existing dry preset fixture."""
import json
from pathlib import Path

import numpy as np
import pedalboard
import soundfile as sf

from preset_harness import apply_and_render, find_vst3, load_factory_presets, k_weighted_lufs, slugify
from test_controls import select_akai

out = Path("build/v02/listening")
out.mkdir(parents=True, exist_ok=True)
dry, rate = sf.read("validation/audio/presets/dry_mix.wav",dtype="float32")
level = k_weighted_lufs(dry, rate)
sf.write(out/"dry.wav",dry,rate,subtype="FLOAT")
binary = str(find_vst3("build/cpu").resolve())
chow, akai = [pedalboard.load_plugin(binary) for _ in range(2)]
select_akai(akai)
presets = load_factory_presets()
results = {}
for name, params in [("Core", dict(mix=1.,bias=.5)), *presets.items()]:
    if params.get("tape_speed") == "3.75 IPS":
        np.testing.assert_array_equal(apply_and_render(akai,dry,rate,params),dry)
        results[name] = {"status":"Akai unavailable, verified dry"}
        continue
    results[name] = {}
    for family,fx in [("chow",chow),("akai",akai)]:
        wet = apply_and_render(fx,dry,rate,params)
        gain = level-k_weighted_lufs(wet,rate)
        matched = wet*10**(gain/20)
        delta = k_weighted_lufs(matched,rate)-level
        assert abs(delta)<.05 and np.isfinite(matched).all()
        sf.write(out/f"{slugify(name)}_{family}.wav",matched,rate,subtype="FLOAT")
        results[name][family] = dict(trim_db=float(gain), residual_lu=float(delta),
                                     peak=float(abs(matched).max()))
Path("validation/family-presets.json").write_text(json.dumps(results,indent=2))
