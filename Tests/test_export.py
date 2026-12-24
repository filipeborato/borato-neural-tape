"""Metadata contract, independent of PyTorch and local checkpoints."""
from pathlib import Path
import sys
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "ML"))
from packs import pack

a = pack("akai-4000d", "Maxell", 7.5, 96000, 16)
b = pack("akai-4000d", "Maxell", 7.5, 96000, 32)
c = pack("virtual-tape", "CHOWTape", 7.5, 96000, 16)
assert len({a["id"], b["id"], c["id"]}) == 3
assert a["quality"] == "STD" and b["quality"] == "HQ"
assert a["source_rate"] == 44100 and "teacher_sha256" not in a
s = pack("akai-4000d", "Scotch", 3.75, 96000, 16)
assert s["id"] == "nt1-akai-96000-3.75" and "Scotch" in s["profile"]
# Each capture keeps the checksum of the archive it was read from.
assert s["archive_md5"] == "71d03a5339f3276223ec293effe0e161" and "archive_md5" not in a
for tape, ips, rate, width in (("Scotch",7.5,44100,16),("Maxell",3.75,44100,16),
                                ("Maxell",7.5,44100,32),("Maxell",7.5,48000,64)):
    try:
        pack("akai-4000d",tape,ips,rate,width)
    except ValueError:
        continue
    raise AssertionError("Invalid pack accepted")


import hashlib
import json
root = Path(__file__).resolve().parents[1]
seen = set()
for manifest in (root/"Models/Manifest").glob("*.json"):
    meta = json.loads(manifest.read_text())
    expected = pack(*(meta[k] for k in ("family","tape","ips","rate","hidden")))
    assert all(meta[key]==value for key,value in expected.items())
    assert meta["id"] == manifest.stem and manifest.stem not in seen
    seen.add(manifest.stem)
    assert ("teacher_sha256" in meta) == (meta["family"] == "virtual-tape")
    for folder,suffix,key in (("Models/Weights",".bin","sha256"),("Tests/Vectors",".test","vector_sha256")):
        data = (root/folder/(manifest.stem+suffix)).read_bytes()
        assert hashlib.sha256(data).hexdigest() == meta[key]
assert len(seen) == 24
