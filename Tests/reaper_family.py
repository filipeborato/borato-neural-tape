"""Create an Akai project fixture, then verify REAPER's independently saved state and render."""
import base64
from pathlib import Path
import re
import sys

import numpy as np
import soundfile as sf
from pedalboard import load_plugin
from test_controls import select_akai

host = Path("build/host")


def component(project):
    text = project.read_text(encoding="utf8")
    chunk = text.split('<VST "VST3: Borato NT-1',1)[1].split("\n",2)[2].split("\n      >",1)[0]
    lines = chunk.splitlines()[:-1]
    data = base64.b64decode("".join(lines))
    assert b'<NT1 version="7"' in data
    return text, "\n".join(lines), data


def main():
    if sys.argv[1] == "prepare":
        text, original, blob = component(host/"test.RPP")
        # Two spaces preserve the enclosing VST3 byte counts.
        akai = blob.replace(b'"virtual-tape"',b'"akai-4000d"  ').replace(b"nt1-chow-",b"nt1-akai-")
        assert akai != blob and len(akai)==len(blob)
        encoded = base64.b64encode(akai).decode()
        lines = "\n".join("        "+encoded[i:i+128] for i in range(0,len(encoded),128))
        (host/"akai_input.RPP").write_text(text.replace(original,lines),encoding="utf8")
    else:
        _, _, blob = component(host/"preset_akai_restored.RPP")
        assert b'modelFamily="akai-4000d"' in blob and b"nt1-akai-gru16-v1" in blob
        plugin = Path(re.search(r"binary ([^<]+)<",Path("validation/reaper.txt").read_text())[1])
        fx = load_plugin(str(plugin.resolve()))
        fx.mix = 1.
        dry, sr = sf.read("validation/audio/dry.wav",dtype="float32")
        chow = fx(dry,sr)
        select_akai(fx)
        expected = fx(dry,sr)
        actual, rate = sf.read(host/"akai_restored.wav",dtype="float32")
        assert sr == rate and np.std(chow-expected) > .001
        error = float(np.max(abs(actual-expected[:,None])))
        assert error < 1e-4, error
        print("Akai REAPER restore vs VST3 max error",error)


if __name__ == "__main__":
    main()
