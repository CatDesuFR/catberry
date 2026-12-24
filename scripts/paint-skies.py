#!/usr/bin/env python3
"""Paints Chablis's built-in skies (original artwork) into assets/skies/. Needs numpy and Pillow."""
import os, sys
import numpy as np
from PIL import Image

N = 1024
FACES = {'ft': ((0,0,1),(1,0,0),(0,1,0)), 'lf': ((1,0,0),(0,0,-1),(0,1,0)), 'bk': ((0,0,-1),(-1,0,0),(0,1,0)),
         'rt': ((-1,0,0),(0,0,1),(0,1,0)), 'up': ((0,1,0),(0,0,1),(1,0,0)), 'dn': ((0,-1,0),(0,0,1),(-1,0,0))}
G = np.random.default_rng(66).random((256, 256))

def noise(x, y):
    xi, yi = np.floor(x).astype(int), np.floor(y).astype(int)
    u, v = x - xi, y - yi
    u, v = u*u*(3-2*u), v*v*(3-2*v)
    g = lambda a, b: G[a & 255, b & 255]
    return (g(xi,yi)*(1-u)+g(xi+1,yi)*u)*(1-v) + (g(xi,yi+1)*(1-u)+g(xi+1,yi+1)*u)*v

def fbm(x, y, o=6): return sum(noise(x*2**i+17*i, y*2**i-9*i)*.5**(i+1) for i in range(o))
def ss(a, b, x): t = np.clip((x-a)/(b-a), 0, 1); return t*t*(3-2*t)
def C(h): return np.array([int(h[i:i+2], 16) for i in (0, 2, 4)], float)
def mix(a, b, t): return a + (b-a)*t[..., None]

SKIES = {
 'vineyard-sunset': dict(sun=(.25,.17,1), stops=[(-.02,'F9DE9A'),(.10,'F6C88C'),(.25,'E9B7A0'),(.5,'A9A6C4'),(1,'6C83B5')],
    glow=('FFE9AE',.75,9), disc=('FFFBEA',.9990), clouds=(.47,.68,.85,'C99AA4','FFF0CF'), hills=('C9B27E','9FA35F','6F7F3C','4F6128'), haze='F3D58F'),
 'morning-mist': dict(sun=(-.4,.12,1), stops=[(-.02,'F3EFE2'),(.12,'E6E8E0'),(.3,'CBDADF'),(.6,'A7C3D3'),(1,'86ABC6')],
    glow=('FFF6DC',.8,6), disc=('FFFDF4',.9992), clouds=(.5,.8,.55,'D3DCDF','FFFFFF'), hills=('D9DED2','B9C6B4','93A78C','7E9478'), haze='F1EEDF', mist=.85),
 'harvest-moon': dict(sun=(.2,.42,1), stops=[(-.02,'4A3A55'),(.1,'3A3357'),(.3,'232750'),(.6,'151B3D'),(1,'0C1130')],
    glow=('F2B866',.38,14), disc=('FBE3A8',.9965), clouds=(.52,.75,.55,'1E2142','6F6484'), hills=('3B3550','2A2B40','1D2230','151A25'), haze='5A4560', stars=1, moon=1),
 'northern-lights': dict(sun=(0,-.5,1), stops=[(-.02,'16324A'),(.12,'10294A'),(.35,'0B1B3C'),(.7,'070F28'),(1,'050A1E')],
    glow=('16324A',0,9), disc=None, clouds=None, hills=('16283A','101E2C','0B1621','0B1621'), haze='16324A', stars=1.2, aurora=1),
 'clear-day': dict(sun=(.5,.7,.8), stops=[(-.02,'DDEFF7'),(.1,'BFE0F3'),(.3,'8CC4EC'),(.6,'5BA3E0'),(1,'3B82CF')],
    glow=('FFFFFF',.55,22), disc=('FFFFFA',.9988), clouds=(.55,.72,.92,'C4D6E6','FFFFFF'), hills=('B9CFA0','93B56B','6E9A45','588536'), haze='DDEFF7'),
}

def paint(name, f, r, u):
    s = SKIES[name]
    t = (np.arange(N)*2+1)/N - 1
    X, Y = np.meshgrid(t, -t)
    d = np.array(f) + X[..., None]*np.array(r) + Y[..., None]*np.array(u)
    d = d/np.linalg.norm(d, axis=2, keepdims=True)
    sun = np.array(s['sun'], float); sun /= np.linalg.norm(sun)
    h, az, toward = d[..., 1], np.arctan2(d[..., 0], d[..., 2]), np.clip(d @ sun, -1, 1)
    c = np.stack([np.interp(h, [q[0] for q in s['stops']], [C(q[1])[k] for q in s['stops']]) for k in range(3)], -1)
    if s.get('stars'):
        # Points spread evenly over the sphere, drawn as tiny soft dots.
        rs = np.random.default_rng(7); n = 1700
        p = rs.normal(size=(n, 3)); p /= np.linalg.norm(p, axis=1, keepdims=True)
        light = np.zeros(h.shape)
        for q, b in zip(p[p[:, 1] > .02], rs.random(n)**3):
            fwd = q @ np.array(f)
            if fwd < .5: continue
            x, y = ((q @ np.array(r))/fwd+1)*N/2-.5, (1-(q @ np.array(u))/fwd)*N/2-.5
            if not (-4 < x < N+4 and -4 < y < N+4): continue
            x0, x1, y0, y1 = max(0,int(x)-4), min(N,int(x)+5), max(0,int(y)-4), min(N,int(y)+5)
            if x0 >= x1 or y0 >= y1: continue
            yy, xx = np.mgrid[y0:y1, x0:x1]
            light[y0:y1, x0:x1] += (.35+.65*b)*np.exp(-((xx-x)**2+(yy-y)**2)/(1.1+1.6*b))
        c = c + (np.clip(light, 0, 1)*ss(.03, .25, h)*s['stars']*190)[..., None]*np.array([1, .98, .92])
    col, k, sharp = s['glow']
    c = mix(c, C(col), k*np.exp(-(1-toward)*sharp)*np.exp(-np.clip(h, 0, 1)*(.3 if s.get('moon') else 1.5)))
    if s.get('aurora'):
        p = 1/(np.clip(h, 0, 1)+.25); ax, ay = d[..., 0]*p, d[..., 2]*p
        for i, (cc, off) in enumerate((('4BE3A0', 0), ('37C8B4', 1.1), ('9A6BE0', 2.3))):
            wave = ay*.9 + off - 1.2 + .7*np.sin(ax*.9+off*2) + .5*(fbm(ax*.8+i*9, ay*.5+4, 4)-.5)
            band = np.exp(-(wave/.34)**2)
            rays = .55+.45*fbm(ax*7+i*31, ay*.8, 3)*1.6
            c = c + (band*rays*ss(.03, .22, h)*.62)[..., None]*C(cc)
    if s['disc']:
        size = s['disc'][1]
        disc = C(s['disc'][0])*np.ones(c.shape)
        if s.get('moon'): disc = disc*(1-.16*ss(.45, .7, fbm(d[..., 0]*26, d[..., 1]*26, 4)))[..., None]
        c = mix(c, disc, ss(size, size+(1-size)*.12, toward))
    if s['clouds']:
        lo, hi, amount, dark, bright = s['clouds']
        p = 1/(np.clip(h, 0, 1)+.16); cx, cy = d[..., 0]*p*1.1, d[..., 2]*p*1.9
        n = fbm(cx+5, cy+3)
        m = ss(lo, hi, n)*ss(.02, .16, h)*(1-.45*ss(.55, 1, h))
        lit = ss(0, .13, n-fbm(cx+5+.12*sun[0], cy+3+.2, 4)+.04)
        c = mix(c, mix(C(dark)*np.ones(c.shape), C(bright), lit), m*amount)
    far, mid, near, row = s['hills']
    for a, b, hc, sd in ((.055, .045, far, 1.), (.02, .045, mid, 2.3), (-.03, .05, near, 4.1)):
        ridge = a+b*(np.sin(az*2+sd)*.4+np.sin(az*3+sd*2.1)*.35+np.sin(az*7+sd*3.3)*.12+np.sin(az*13+sd)*.05)
        base = mix(C(hc)*np.ones(c.shape), C(s['haze']), .35*np.exp(-(1-toward)*4))
        if sd == 4.1:
            q = 1/np.clip(-h+.03, .03, 1)
            stripes = .5+.5*np.sin(d[..., 0]*q*16+1.2*np.sin(d[..., 2]*q*.6))
            base = mix(base, C(row), stripes*ss(.06, .22, -h)*(1-ss(.8, 1., -h))*.55)
        c = mix(c, base, ss(-.0015, .0015, ridge-h))
        if s.get('mist'): c = mix(c, C(s['haze']), s['mist']*.55*np.exp(-((h-a+.02)/.035)**2))
    return np.clip(c+np.random.default_rng(3).normal(0, .6, c.shape), 0, 255).round().astype(np.uint8)

if __name__ == '__main__':
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'assets', 'skies')
    for name in sys.argv[1:] or SKIES:
        os.makedirs(os.path.join(out, name), exist_ok=True)
        for face, v in FACES.items():
            Image.fromarray(paint(name, *v)).save(os.path.join(out, name, face + '.jpg'), quality=93, subsampling=0)
