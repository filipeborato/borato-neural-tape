"""Train causal waveform models and select checkpoints on validation only."""
import argparse
import json
from pathlib import Path
import time

import numpy as np
import torch
from torch import nn

from metrics import Losses
from teacher import DATA, RATES, HQ_RATES, SPEEDS

RUNS = Path("build/runs")
DEVICE = "cuda" if torch.cuda.is_available() else "cpu"


class TapeGRU(nn.Module):
    def __init__(self, hidden):
        super().__init__()
        self.gru = nn.GRU(1, hidden, batch_first=True)
        self.linear = nn.Linear(hidden, 1)

    def forward(self, x, state=None):
        h, state = self.gru(x.unsqueeze(-1), state)
        return self.linear(h).squeeze(-1), state


def windows(profile, split, length):
    a = np.load(DATA / f"{profile}-{split}.npy", allow_pickle=False, mmap_mode="c")
    assert np.isfinite(a).all() and a.shape[-1] == 2
    n = (a.shape[1]//length)*length
    return torch.from_numpy(a[:,:n].reshape(-1,length,2)).to(DEVICE)


@torch.no_grad()
def evaluate(model, data, losses):
    pred = torch.cat([model(chunk[:,:,0])[0] for chunk in data.split(32)])
    return losses.report(pred[:,64:], data[:,64:,1])


def train(profile, hidden, objective, steps, context_length=64, *, seed=19, initial=None,
          batch_size=48, final_test=True):
    torch.manual_seed(seed)
    start = time.perf_counter()
    model = TapeGRU(hidden).to(DEVICE)
    if initial:
        model.load_state_dict(torch.load(initial, map_location=DEVICE, weights_only=True))
    losses = Losses(DEVICE)
    optimizer = torch.optim.Adam(model.parameters(), lr=.007)
    schedule = torch.optim.lr_scheduler.CosineAnnealingLR(optimizer, steps, eta_min=.0005)
    train_set = windows(profile,"train",320+context_length)
    val = windows(profile,"val",1024)[:96]
    name = f"{profile}-{hidden}-{objective}-{steps}"
    if not final_test:
        name += f"-{seed}-{'transfer' if initial else 'scratch'}"
    path = RUNS / (name+".pt")
    best = float("inf")
    for i in range(steps):
        batch = train_set[torch.randint(len(train_set),(batch_size,),device=DEVICE)]
        x, y = batch.unbind(-1)
        with torch.no_grad():
            _, context = model(x[:,:context_length])
        prediction, _ = model(x[:,context_length:],context)
        loss = losses.compute(prediction, y[:,context_length:], objective)
        optimizer.zero_grad(set_to_none=True)
        loss.backward()
        nn.utils.clip_grad_norm_(model.parameters(),1.)
        optimizer.step()
        schedule.step()
        if (i+1) % max(1,steps//4) == 0:
            metrics = evaluate(model,val,losses)
            if metrics["combined"] < best:
                best = metrics["combined"]
                torch.save(model.state_dict(), path)
                selected = dict(validation=metrics, step=i+1)
    model.load_state_dict(torch.load(path,weights_only=True))
    metrics = evaluate(model,windows(profile,"test",1024),losses) if final_test else selected["validation"]
    report = dict(context=context_length,name=name, hidden=hidden, objective=objective, steps=steps,
                  params=sum(p.numel() for p in model.parameters()), **selected,
                  seed=seed, batch_size=batch_size, initial=initial.name if initial else None, device=DEVICE, elapsed=time.perf_counter()-start)
    if final_test:
        report["test"] = metrics
    print(name, round(report["elapsed"],2), metrics, flush=True)
    Path(f"validation/{name}.json").write_text(json.dumps(report,indent=2))
    return report


if __name__ == "__main__":
    cli = argparse.ArgumentParser()
    cli.add_argument("suite", choices=["ablation","profiles","hq","pair"])
    cli.add_argument("--profile", default="48000-7.5")
    cli.add_argument("--context", type=int, default=64)
    cli.add_argument("--width", type=int, default=16)
    cli.add_argument("--steps", type=int, default=300)
    cli.add_argument("--loss", default="esr")
    a = cli.parse_args()
    torch.set_num_threads(2)
    print(DEVICE, torch.cuda.get_device_name() if DEVICE == "cuda" else "", flush=True)
    RUNS.mkdir(exist_ok=True)
    if a.suite == "ablation":
        for width in [16,32,64,128]:
            train(a.profile,width,"esr",a.steps)
        for loss in ["mae","mse","combined","sc","stft"]:
            train(a.profile,16,loss,a.steps)
    elif a.suite == "profiles":
        for rate in RATES:
            for speed in SPEEDS:
                train(f"{rate}-{speed}",a.width,a.loss,a.steps)
    elif a.suite == "hq":
        for rate in HQ_RATES:
            ctx = 512 if rate == 192000 else 384 if rate == 96000 else 256
            steps = 4000 if rate >= 96000 else 3000
            for speed in SPEEDS:
                train(f"{rate}-{speed}", 32, "mae", steps, ctx)
    else:
        train(a.profile,a.width,a.loss,a.steps,a.context)
