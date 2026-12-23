"""Zenodo 8085482. Stream WAVs only, never load downloaded pickle objects."""
import argparse
import hashlib
import io
import math
import subprocess
import tarfile
from pathlib import Path

import numpy as np
import soundfile as sf
from scipy.signal import find_peaks, resample_poly

DIGEST = {"AKAI": "71d03a5339f3276223ec293effe0e161", "CHOWTAPE": "c7f13311ede24e0f1e9ff75e129d8c99"}


def download(name, subset=False):
    path = Path(f"build/{name}.tar")
    url = f"https://zenodo.org/records/8085482/files/neural-tape-audio_{name}.tar"
    path.parent.mkdir(exist_ok=True)
    path.touch(exist_ok=True)
    if subset:
        size = 3033886720
        if path.stat().st_size < size:
            subprocess.run(["curl", "-fL", "--range", f"0-{size-1}", url, "-o", path], check=True)
        digest = hashlib.sha256()
        with path.open("rb") as stream:
            for n in range(0,size,2**20):
                digest.update(stream.read(min(size-n,2**20)))
        if digest.hexdigest() != "484ce9165c88ea80256caae26fcec8612b7b85e0520f3ff4451049f97511b096":
            raise ValueError("Akai subset checksum mismatch")
        return path
    with path.open("rb") as f:
        if hashlib.file_digest(f, "md5").hexdigest() != DIGEST[name]:
            subprocess.run(["curl", "-fL", "--retry", "3", "-C", "-", url, "-o", path], check=True)
    with path.open("rb") as f:
        if hashlib.file_digest(f, "md5").hexdigest() != DIGEST[name]:
            raise ValueError("Archive checksum mismatch")
    return path


def pulses(track, rate):
    magnitude = abs(track)
    ticks = find_peaks(magnitude, distance=.007*rate, prominence=.16*magnitude.max())[0]
    if ticks.size < 5:
        raise ValueError("Too few pulses")
    # Repair at most one missing pilot per gap. Reject ambiguous timing.
    periods = np.rint(np.diff(ticks)/(rate/100)).astype(int)
    if (np.any((periods<1)|(periods>2)) or
            np.max(abs(np.diff(ticks)-periods*rate/100)) > .001*rate):
        raise ValueError("Ambiguous 100 Hz reference pulses")
    missing = np.flatnonzero(periods==2)
    return np.insert(ticks,missing+1,(ticks[missing]+ticks[missing+1])//2)


def align(x, y, rate):
    a, b = pulses(x[:,1], rate), pulses(y[:,1], rate)
    count = min(a.size, b.size)
    if abs(a[0]-b[0]) > .5*rate:
        raise ValueError("Unexpected lead-in")
    index = np.arange(a[0], a[count-1])
    capture = np.interp(index, a[:count], b[:count])
    return np.column_stack((x[index,0], np.interp(capture, np.arange(len(y)), y[:,0])))


def prepare(archive, profile, rate, seconds, pilot=True):
    pairs = {}
    with tarfile.open(archive, "r|gz", bufsize=2**20) as stream:
        for entry in stream:
            path = Path(entry.name)
            if not entry.isfile() or profile not in entry.name or path.suffix != ".wav":
                continue
            split = path.parent.name.lower()
            role, _, source = path.name.partition("_")
            if role not in ("input","target") or split not in ("train","val","test"):
                continue
            raw = stream.extractfile(entry).read(192000*8*(seconds+1))
            x, sr = sf.read(io.BytesIO(raw), dtype="float32", always_2d=True)
            if not np.isfinite(x).all():
                raise ValueError(path)
            pair = pairs.setdefault((split, source), {})
            pair[role] = x[:sr*seconds], sr
            if len({s for (s,_), p in pairs.items() if len(p)==2}) == 3:
                break
    output = Path("build/pairs")
    output.mkdir(exist_ok=True)
    seen = set()
    written = set()
    for (split, source), pair in pairs.items():
        if len(pair) != 2 or split in written:
            continue
        (x,sr), (y,yr) = pair["input"], pair["target"]
        identity = hashlib.sha256(x[:,0].tobytes()).hexdigest()
        if sr != yr or identity in seen:
            raise ValueError("Rate mismatch or source repeated across splits")
        seen.add(identity)
        written.add(split)
        data = align(x,y,sr) if pilot else np.column_stack((x[:,0],y[:,0]))
        divisor = math.gcd(rate,sr)
        data = resample_poly(data, rate//divisor, sr//divisor, axis=0)
        print(split, source, data.shape, np.corrcoef(data.T)[0,1])
        np.save(output / f"{profile}-{rate}-{split}", data[None].astype("f"))


    if len(written) != 3:
        raise ValueError("Incomplete dataset")


if __name__ == "__main__":
    cli = argparse.ArgumentParser()
    cli.add_argument("name", choices=DIGEST)
    cli.add_argument("profile")
    cli.add_argument("--rate", type=int, default=44100)
    cli.add_argument("--seconds", type=int, default=30)
    cli.add_argument("--aligned", action="store_true")
    cli.add_argument("--subset", action="store_true")
    args = cli.parse_args()
    if not 1 <= args.seconds <= 600 or args.rate not in (44100,48000,96000):
        cli.error("Invalid duration or rate")
    if not args.profile or any(c in args.profile for c in "/\\:"):
        cli.error("Invalid profile")
    if args.subset and (args.name != "AKAI" or args.profile != "AKAI_IPS[7.5]_MAXELL" or args.seconds > 30):
        cli.error("Only the first Maxell 7.5 IPS pairs are pinned for the local subset")
    prepare(download(args.name,args.subset), args.profile, args.rate, args.seconds, not args.aligned)
