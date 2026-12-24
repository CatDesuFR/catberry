#!/usr/bin/env python3
"""Makes Chablis's starter sounds (original, built from sine waves and noise). Needs numpy."""
import os, wave
import numpy as np
R = 44100
rng = np.random.default_rng(5)
def T(s): return np.arange(int(R*s))/R
def tone(f, s, decay, harm=(1, .3, .1)):
    t = T(s); return sum(a*np.sin(2*np.pi*f*(i+1)*t) for i, a in enumerate(harm))*np.exp(-t*decay)
def drop(f0, f1, s, decay): t = T(s); return np.sin(2*np.pi*np.cumsum(f1+(f0-f1)*np.exp(-t*30))/R)*np.exp(-t*decay)
def hiss(s, decay): x = rng.normal(size=int(R*s)); return np.diff(x, prepend=0)*np.exp(-T(s)*decay)*.5
def at(*parts):
    out = np.zeros(int(R*max(o+len(p)/R for o, p in parts))+1)
    for o, p in parts: i = int(o*R); out[i:i+len(p)] += p
    return out
def glass(f, s=.9): return at((0, tone(f, s, 6, (1, 0, .25))), (0, tone(f*2.76, s, 11, (.45,))), (0, tone(f*5.4, s, 20, (.2,))))
S = {'hit': at((0, drop(900, 260, .12, 38)), (0, hiss(.03, 160))),
     'headshot': at((0, glass(1850, .5)*.8), (0, hiss(.03, 120))),
     'kill': at((0, drop(500, 90, .3, 14)), (.03, glass(1320, .7)*.6), (.10, glass(1980, .7)*.5)),
     'click': at((0, tone(1500, .05, 110)), (0, hiss(.012, 400)*.4)),
     'win': at(*[(i*.11, glass(f, 1.1)*.7) for i, f in enumerate((784, 988, 1175, 1568))]),
     'lose': at(*[(i*.17, tone(f, .7, 5)*.8) for i, f in enumerate((440, 370, 294))])}
out = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'assets', 'sounds')
for name, x in S.items():
    fade = np.minimum(1, np.arange(len(x))[::-1]/(R*.01))
    x = (x*fade/np.abs(x).max()*.8*32767).astype('<i2')
    with wave.open(os.path.join(out, name+'.wav'), 'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(R); w.writeframes(x.tobytes())
