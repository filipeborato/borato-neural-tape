"""Probe 16-unit loss candidates against the same nonlinear teacher."""
import csv
from pathlib import Path
import numpy as np
import pedalboard
import torch

from teacher import VST, record
from train import TapeGRU, RUNS, DEVICE

rate = 48000
t = np.arange(4800)/rate
sine = np.sin(2*np.pi*500*t)
envelope = np.exp(-100*t)
signals = np.stack([sine*.1, sine*.9, envelope*np.sin(2*np.pi*125*t),
                    .8*np.sin(2*np.pi*50*t)]).astype("f")
fx = pedalboard.load_plugin(str(VST.resolve()))
fx.wow_flutter_on_off = fx.tone_on_off = False
fx.tape_mode = "NR8"
fx.oversampling_mode = "Linear Phase"
fx.tape_speed = 7.5
target = np.stack([record(fx,x,rate,-2)[:,1] for x in signals])


def describe(y):
    spectrum = np.fft.rfft(y[:2,2400:])/1200
    fundamental = spectrum[:,25]
    gain = 20*np.log10(abs(fundamental)/[.1,.9])
    phase = np.angle(fundamental[1]*1j,deg=True)
    third = 20*np.log10(abs(spectrum[1,75]/fundamental[1]))
    loop = np.sum(y[3,3840:-1]*np.diff(signals[3,3840:]))
    transient = np.linalg.norm(y[2]-target[2])/np.linalg.norm(target[2])
    return phase,third,gain[1]-gain[0],loop,transient


with torch.no_grad(), Path("validation/loss-probes.csv").open("w",newline="") as file:
    writer = csv.writer(file)
    writer.writerow(["objective","phase_deg","h3_dbc","compression_db","loop_area_50Hz","attack_relative_error"])
    writer.writerow(["CHOWTape",*describe(target)])
    for path in sorted(RUNS.glob("48000-7.5-16-*-300.pt")):
        net = TapeGRU(16).to(DEVICE)
        net.load_state_dict(torch.load(path,weights_only=True,map_location=DEVICE))
        y,_ = net(torch.from_numpy(signals).to(DEVICE))
        writer.writerow([path.stem.split("-")[3], *describe(y.cpu().numpy())])
