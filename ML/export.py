"""Export flat little-endian float32 weight packs plus independent PyTorch vectors."""
import argparse
import hashlib
import json
from pathlib import Path

import numpy as np
import torch

from teacher import RATES, HQ_RATES, SPEEDS, HASH
from train import TapeGRU, RUNS

CHECK = Path("build/vectors")


@torch.no_grad()
def export(name, publish=False, hq=False):
    profile, width, loss, steps = name.rsplit("-",3)
    rate, ips = profile.split("-")
    hidden = int(width)
    net = TapeGRU(hidden)
    state = torch.load(RUNS / (name+".pt"),map_location="cpu",weights_only=True)
    net.load_state_dict(state)
    data = [state["gru.weight_ih_l0"],state["gru.weight_hh_l0"].T,
            state["gru.bias_ih_l0"],state["gru.bias_hh_l0"],state["linear.weight"],state["linear.bias"]]
    flat = torch.cat([p.reshape(-1) for p in data]).numpy().astype("<f4")
    assert np.isfinite(flat).all() and len(flat) == 3*hidden**2 + 10*hidden + 1
    ident = f"nt1-hq-{rate}-{ips}" if hq else f"nt1-{rate}-{ips}"
    raw = flat.tobytes()
    (CHECK / (name+".bin")).write_bytes(raw)
    x = torch.randn(4,2048,generator=torch.Generator().manual_seed(123))*.4
    x[0].zero_()
    x[1].zero_()
    x[1,0] = 1
    x[2] = torch.sin(torch.arange(2048)*.134)
    y, _ = net(x)
    torch.stack((x,y)).numpy().astype("<f4").tofile(CHECK / (name+".test"))
    if publish:
        (Path("Tests/Vectors") / (ident+".test")).write_bytes((CHECK / (name+".test")).read_bytes())
        meta = dict(id=ident,version=1,architecture="GRU+Linear",hidden=hidden,
                    layout="f32le ih hh.T bias_ih bias_hh linear bias / rzn",
                    sha256=hashlib.sha256(raw).hexdigest(),rate=int(rate),input_channels=1,
                    output_channels=1,recurrent_state="per-channel",conditioned=[],
                    profile=f"CHOWTape 2.11.4 {ips} IPS" + (" (HQ 2x)" if hq else ""),
                    capabilities=["causal","dual-mono"],
                    normalization="none",license="AGPL-3.0-only",source="ML/teacher.py",
                    teacher_sha256=HASH,run=name)
        Path(f"Models/Weights/{ident}.bin").write_bytes(raw)
        Path(f"Models/Manifest/{ident}.json").write_text(json.dumps(meta,indent=2))


if __name__ == "__main__":
    cli = argparse.ArgumentParser()
    cli.add_argument("--publish",action="store_true",help="package the selected six NT-1 STD models")
    cli.add_argument("--publish-hq",action="store_true",help="package the selected six NT-1 HQ GRU32 models")
    args = cli.parse_args()
    torch.set_num_threads(1)
    CHECK.mkdir(exist_ok=True)
    for run in sorted(RUNS.glob("*.pt")):
        export(run.stem)
    if args.publish:
        for rate in RATES:
            for ips in SPEEDS:
                steps = 4000 if rate == 96000 else 3000
                export(f"{rate}-{ips}-16-mae-{steps}",True)
    if args.publish_hq:
        for rate in HQ_RATES:
            for ips in SPEEDS:
                steps = 4000 if rate >= 96000 else 3000
                export(f"{rate}-{ips}-32-mae-{steps}",True,hq=True)
