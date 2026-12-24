"""Export flat little-endian float32 weight packs plus independent PyTorch vectors."""
import argparse
import hashlib
import json
from pathlib import Path

import numpy as np
import torch

from teacher import RATES, HQ_RATES, SPEEDS, HASH
from train import TapeGRU, RUNS
from packs import pack

CHECK = Path("build/vectors")


@torch.no_grad()
def export(name, metadata=None, runs=RUNS):
    state = torch.load(runs / (name+".pt"),map_location="cpu",weights_only=True)
    hidden = state["linear.weight"].shape[1]
    net = TapeGRU(hidden)
    net.load_state_dict(state)
    data = [state["gru.weight_ih_l0"],state["gru.weight_hh_l0"].T,
            state["gru.bias_ih_l0"],state["gru.bias_hh_l0"],state["linear.weight"],state["linear.bias"]]
    flat = torch.cat([p.reshape(-1) for p in data]).numpy().astype("<f4")
    if not np.isfinite(flat).all() or len(flat) != 3*hidden**2 + 10*hidden + 1:
        raise ValueError("Invalid weight pack")
    raw = flat.tobytes()
    (CHECK / (name+".bin")).write_bytes(raw)
    x = torch.randn(4,2048,generator=torch.Generator().manual_seed(123))*.4
    x[0].zero_()
    x[1].zero_()
    x[1,0] = 1
    x[2] = torch.sin(torch.arange(2048)*.134)
    y, _ = net(x)
    torch.stack((x,y)).numpy().astype("<f4").tofile(CHECK / (name+".test"))
    if metadata:
        ident = metadata["id"]
        if hidden != metadata["hidden"]:
            raise ValueError("Checkpoint width mismatch")
        meta = dict(version=1,architecture="GRU+Linear", **metadata,
                    layout="f32le ih hh.T bias_ih bias_hh linear bias / rzn",
                    sha256=hashlib.sha256(raw).hexdigest(),input_channels=1,
                    output_channels=1,recurrent_state="per-channel",conditioned=[],
                    capabilities=["causal","dual-mono"],run=name)
        meta["license"] = "AGPL-3.0-only" if meta["family"]=="virtual-tape" else "Local evaluation - rights review pending"
        weights = Path(f"Models/Weights/{ident}.bin")
        if weights.exists() and weights.read_bytes() != raw:
            raise ValueError(f"Pack ID collision: {ident}")
        vector = (CHECK / (name+".test")).read_bytes()
        meta["vector_sha256"] = hashlib.sha256(vector).hexdigest()
        (Path("Tests/Vectors") / (ident+".test")).write_bytes(vector)
        weights.write_bytes(raw)
        Path(f"Models/Manifest/{ident}.json").write_text(json.dumps(meta,indent=2))


def publish_akai(work):
    for report in sorted(work.glob("result-*.json")):
        result = json.loads(report.read_text())
        if not result["passed"]:
            raise ValueError(f"Validation failed: {report}")
        name = result["selected"]
        meta = pack("akai-4000d","Maxell",7.5,result["rate"],result["hidden"])
        runs = work / "build/runs"
        sha = hashlib.sha256((runs / (name+".pt")).read_bytes()).hexdigest()
        if sha != result["checkpoint_sha256"] or not name.startswith(f"maxell-{meta['rate']}-{meta['hidden']}-"):
            raise ValueError("Checkpoint does not match validation")
        meta["checkpoint_sha256"] = sha
        meta["training"] = json.loads((work/f"validation/{name}.json").read_text())
        meta["test"] = result["scores"]["test"][name]
        export(name, meta, runs)


if __name__ == "__main__":
    cli = argparse.ArgumentParser()
    cli.add_argument("--publish",action="store_true",help="package the selected six NT-1 STD models")
    cli.add_argument("--publish-hq",action="store_true",help="package the selected six NT-1 HQ GRU32 models")
    cli.add_argument("--akai",type=Path,help="Verified Maxell experiment directory")
    args = cli.parse_args()
    torch.set_num_threads(1)
    CHECK.mkdir(exist_ok=True)
    if args.akai:
        publish_akai(args.akai)
        raise SystemExit
    for run in sorted(RUNS.glob("*.pt")):
        export(run.stem)
    if args.publish:
        for rate in RATES:
            for ips in SPEEDS:
                steps = 4000 if rate == 96000 else 3000
                export(f"{rate}-{ips}-16-mae-{steps}",dict(pack("virtual-tape","CHOWTape",ips,rate,16),teacher_sha256=HASH))
    if args.publish_hq:
        for rate in HQ_RATES:
            for ips in SPEEDS:
                steps = 4000 if rate >= 96000 else 3000
                export(f"{rate}-{ips}-32-mae-{steps}",dict(pack("virtual-tape","CHOWTape",ips,rate,32),teacher_sha256=HASH))
