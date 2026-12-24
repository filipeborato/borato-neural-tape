"""Assemble the local CPU evaluation bundle from a completed Release build."""
from pathlib import Path
from hashlib import sha256
import json
from zipfile import ZipFile, ZIP_DEFLATED

root = Path(__file__).resolve().parents[1]
release = root / "build/cpu/BoratoNT1_artefacts/Release"
destination = root / "build/Borato-NT1-CPU-Windows-x64.zip"
files = {
    "VST3/Borato NT-1.vst3/Contents/x86_64-win/Borato NT-1.vst3",
    "VST3/Borato NT-1.vst3/Contents/Resources/moduleinfo.json",
    "Standalone/Borato NT-1.exe",
}
for manifest in (root/"Models/Manifest").glob("*.json"):
    item = json.loads(manifest.read_text())
    weights = root/"Models/Weights"/(item["id"]+".bin")
    assert sha256(weights.read_bytes()).hexdigest() == item["sha256"]

with ZipFile(destination,"w",compression=ZIP_DEFLATED) as bundle:
    for file in sorted(files):
        bundle.write(release/file,file)
    for file in ["LICENSE","THIRD_PARTY_NOTICES","README.md","CMakeLists.txt","CMakePresets.json",".clang-format"]:
        bundle.write(root/file,file)
    for name in ["Source","ML","Models","Tests","assets","tools","docs","validation",".github"]:
        for path in sorted((root/name).rglob("*")):
            if path.is_file() and "__pycache__" not in path.parts and path.suffix != ".reapeaks":
                bundle.write(path,path.relative_to(root))
with ZipFile(destination) as bundle:
    assert bundle.testzip() is None and files.issubset(bundle.namelist())
    assert len([n for n in bundle.namelist() if n.startswith("Models/Weights/")]) == 12
    print(destination,sha256(destination.read_bytes()).hexdigest())
