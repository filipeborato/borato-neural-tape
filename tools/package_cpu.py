"""Assemble the local CPU evaluation bundle from a completed Release build."""
from pathlib import Path
from hashlib import sha256
import json
import subprocess
from zipfile import ZipFile, ZIP_DEFLATED

root = Path(__file__).resolve().parents[1]
release = root / "build/v02/distribution/BoratoNT1_artefacts/Release"
destination = root / "build/Borato-NT1-0.2.0-CPU-Windows-x64.zip"
files = {
    "VST3/Borato NT-1.vst3/Contents/x86_64-win/Borato NT-1.vst3",
    "VST3/Borato NT-1.vst3/Contents/Resources/moduleinfo.json",
}
for manifest in (root/"Models/Manifest").glob("*.json"):
    item = json.loads(manifest.read_text())
    weights = root/"Models/Weights"/(item["id"]+".bin")
    assert sha256(weights.read_bytes()).hexdigest() == item["sha256"]

if (release/"Standalone").exists():
    raise ValueError("Use a dedicated BUILD_TESTING=OFF build directory")
with ZipFile(destination,"w",compression=ZIP_DEFLATED) as bundle:
    for file in sorted(files):
        bundle.write(release/file,file)
    tracked = subprocess.check_output(["git","ls-files","-z"],cwd=root).decode().split("\0")
    for file in filter(None,tracked):
        bundle.write(root/file,file)
with ZipFile(destination) as bundle:
    assert bundle.testzip() is None and files.issubset(bundle.namelist())
    assert len([n for n in bundle.namelist() if n.startswith("Models/Weights/")]) == 24
    info = bundle.read("VST3/Borato NT-1.vst3/Contents/Resources/moduleinfo.json")
    assert b'"Version": "0.2.0"' in info
    assert not any(n.endswith((".tar",".pt",".npy",".pth")) or n.startswith("build/") for n in bundle.namelist())
    print(destination,sha256(destination.read_bytes()).hexdigest())
