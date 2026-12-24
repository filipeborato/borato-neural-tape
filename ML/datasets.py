"""Zenodo 8085482. Stream WAVs only, never load downloaded pickle objects."""
import argparse
import hashlib
import io
import math
import json
import shutil
from tempfile import TemporaryDirectory
import tarfile
from pathlib import Path

import numpy as np
import soundfile as sf
from scipy.signal import find_peaks, resample_poly

DIGEST = {"AKAI": "71d03a5339f3276223ec293effe0e161", "CHOWTAPE": "c7f13311ede24e0f1e9ff75e129d8c99"}


def download(name, subset=False):
    path = Path(f"build/{name}.tar")
    if not path.is_file():
        raise FileNotFoundError("Supply an authorized local dataset archive")
    if subset:
        size = 3033886720
        digest = hashlib.sha256()
        with path.open("rb") as stream:
            for n in range(0,size,2**20):
                digest.update(stream.read(min(size-n,2**20)))
        if digest.hexdigest() != "484ce9165c88ea80256caae26fcec8612b7b85e0520f3ff4451049f97511b096":
            raise ValueError("Akai subset checksum mismatch")
        return path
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


def prepare(archive, profile, rate, seconds, pilot=True, *, subset=False, output=Path("build/pairs")):
    output.mkdir(parents=True, exist_ok=True)
    pairs, seen = {}, set()
    splits = ("train", "val", "test")
    report = {s:dict(pairs=0,seconds=0.) for s in splits}
    with TemporaryDirectory(dir=output) as tmp:
        with tarfile.open(archive, "r|*", bufsize=2**20) as stream:
            for entry in stream:
                path = Path(entry.name)
                if not entry.isfile() or path.suffix != ".wav" or path.parent.parent.name not in (
                        profile, "ReelToReel_Dataset_MiniPulse100_"+profile):
                    continue
                split = path.parent.name.lower()
                role, _, source = path.name.partition("_")
                if role not in ("input","target") or split not in splits:
                    continue
                pair = pairs.setdefault((split,source),{})
                if role in pair:
                    raise ValueError("Duplicate member")
                member = stream.extractfile(entry)
                if subset:
                    pair[role] = io.BytesIO(member.read(8*44100*(seconds+1)))
                    if len({s for (s,_),p in pairs.items() if len(p)==2}) == 3:
                        break
                else:
                    dest = Path(tmp)/f"{entry.offset}.wav"
                    with dest.open("wb") as f:
                        shutil.copyfileobj(member,f,2**20)
                    with dest.open("rb") as f:
                        header = f.read(8)
                    if header[:4] != b"RIFF" or int.from_bytes(header[4:],"little")+8 > entry.size:
                        raise ValueError("Invalid or truncated WAV")
                    pair[role] = dest

        chunks = {s:[] for s in splits}
        for (split, source), pair in pairs.items():
            if subset and (report[split]["pairs"] or len(pair)!=2):
                continue
            if len(pair)!=2:
                raise ValueError("Incomplete pair")
            with sf.SoundFile(pair["input"]) as inp, sf.SoundFile(pair["target"]) as target:
                sr = inp.samplerate
                if sr!=target.samplerate or inp.channels!=target.channels or inp.channels < 1+pilot:
                    raise ValueError("Invalid channels or sample rates")
                divisor = math.gcd(rate,sr)
                count = 0
                # Work in bounded windows. Reuse the initial pilot delay at later boundaries.
                lead = 0
                for start in range(0,min(len(inp),len(target)),seconds*sr):
                    if start+lead >= len(target):
                        break
                    inp.seek(start)
                    target.seek(start+lead)
                    x,y = [f.read(seconds*sr,dtype="float32",always_2d=True) for f in (inp,target)]
                    if not np.isfinite(x).all() or not np.isfinite(y).all():
                        raise ValueError("Non-finite audio")
                    n = min(len(x),len(y))
                    if n < sr//10:
                        break
                    identity = hashlib.sha256(x[:sr//2,0].tobytes()).hexdigest()
                    if identity in seen:
                        raise ValueError("Source repeated")
                    seen.add(identity)
                    if pilot:
                        data = align(x,y,sr)
                        if start==0:
                            delta = pulses(y[:,1],sr)[0]-pulses(x[:,1],sr)[0]
                            lead = round(delta/(sr/100))*round(sr/100)
                    else:
                        data = np.column_stack((x[:n,0],y[:n,0]))
                    data = resample_poly(data,rate//divisor,sr//divisor,axis=0).astype("f")
                    dest = Path(tmp)/f"{split}-{len(chunks[split])}.npy"
                    np.save(dest,data)
                    chunks[split].append((dest,len(data)))
                    count += len(data)
                    if subset:
                        break
                if not count:
                    raise ValueError("Empty pair")
                report[split]["pairs"] += 1
                report[split]["seconds"] += count/rate
        if not all(chunks.values()):
            raise ValueError("Incomplete dataset")
        for split, parts in chunks.items():
            name = output / f"{profile}-{rate}-{split}.npy"
            samples = sum(n for _,n in parts)
            result = np.lib.format.open_memmap(name,mode="w+",dtype="f",shape=(1,samples,2))
            pos = 0
            for path,n in parts:
                result[0,pos:pos+n] = np.load(path,allow_pickle=False)
                pos += n
            del result
    print(json.dumps(report))
    return report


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
    prepare(download(args.name,args.subset), args.profile, args.rate, args.seconds, not args.aligned, subset=args.subset)
