import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"ML"))

import numpy as np
from datasets import align, pulses

rate = 48000
ticks = np.arange(300,47000,480)
recorded = ticks + 711 + np.rint(7*np.sin(ticks/12000)).astype(int)
x = np.zeros((rate,2))
y = x.copy()
x[ticks,1] = 1
y[recorded,1] = .3
y[recorded[21],1] = 0
x[:,0] = np.sin(np.arange(rate)*.02)
y[:,0] = .6*np.interp(np.interp(np.arange(rate),recorded,ticks),np.arange(rate),x[:,0])
pair = align(x,y,rate)
assert np.max(abs(.6*pair[:,0]-pair[:,1])) < .013
y[recorded[22],1] = 0
try:
    pulses(y[:,1],rate)
except ValueError:
    pass
else:
    raise AssertionError("Unrecoverable clock gaps must fail closed")
