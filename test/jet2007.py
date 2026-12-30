"""python test/jet2007.py : speed of the 2007 Ice 6 water cannon, from video frames 112.35-112.62 s (GUYUvSi4rWE). Camera solved from level objects."""
import numpy as np
Q = lambda x, y: (380 + x/2.226, 80 + y/2.226)       # read off a cut of the 1280 x 720 frame at 112.35 s
P = [((52.04,10.4,11.49),Q(278,163)),((49.54,10.4,11.49),Q(724,160)),((52.04,10.4,10.99),Q(290,130)),((49.54,10.4,10.99),Q(718,128)),((53.02,10.7,12.0),Q(66,147)),((53.02,10.7,10.5),Q(116,50)),((51.04,10.8,11.22),Q(456,60)),((48.3,10.5,10.5),Q(923,72)),((50.53,11.78,17.59),(641,327))]
W = np.array([1,1,1,1,1,1,1,1,.3])
def proj(c, X):
    p, yaw, pit, f = c[:3], c[3], c[4], c[5]*1000; X = np.atleast_2d(X) - p
    F = np.array([np.sin(yaw)*np.cos(pit), np.sin(pit), -np.cos(yaw)*np.cos(pit)]); R = np.cross(F, [0,1,0]); R /= np.linalg.norm(R); U = np.cross(R, F); R = -R      # the game is left-handed
    z = X@F; return np.c_[640 + f*(X@R)*(1)/z, 360 - f*(X@U)/z]
A = np.array([q[0] for q in P]); B = np.array([q[1] for q in P], float); best = None
for flip in (1,):
  for f0 in (.6,.9,1.2):
    for h in (15,18):
      c = np.array([50.5, h, 25, 0, -.45, f0]); lam = 1e-2
      r = lambda c: ((proj(c, A) - B) * W[:,None]).ravel()
      for _ in range(400):
        e = r(c); J = np.array([(r(c + np.eye(6)[i]*1e-5) - e)/1e-5 for i in range(6)]).T; d = np.linalg.solve(J.T@J + lam*np.diag(np.diag(J.T@J)+1e-9), -J.T@e); n = r(c+d)
        if n@n < e@e: c = c + d; lam *= .5
        else: lam *= 3
      k = r(c)@r(c)
      if np.isfinite(k) and (best is None or k < best[0]): best = (k, c)
k, c = best; print("camera", c.round(3), "error px", np.sqrt(k/len(P)).round(2)); print(np.c_[B, proj(c, A).round(1)])
t = np.array([112.35,112.383,112.417,112.45,112.517]); y = np.array([181,158,150,132,117.])
print("the jet's far end (level units z 8.5) is seen at y 117-140, middle 130")
for v in (9,10,11,12,13,14,16,18,20,24):
    for pit in np.arange(-4, 16, .5):
        d = np.linspace(.3, 8.35, 400); a = np.radians(pit); X = np.c_[np.full(400,50.53), 11.03 + d*np.tan(a) - 9.81*d*d/(2*(v*np.cos(a))**2), 16.86 - d]; s = proj(c, X)[:,1]
        if abs(s[-1] - 130) > 3: continue
        T = d/(v*np.cos(a)); pred = lambda t0: np.array([np.interp(q - t0, T, s) for q in t]); o = min((np.abs(pred(t0) - 6 - y).mean(), t0) for t0 in np.arange(111.6, 112.35, .01))
        print(f"v {v:2} pitch {pit:4.1f}: off by {o[0]:4.1f} px, water leaves the barrel at {o[1]:.2f}, front {pred(o[1]).round(0)-6}, height over the crates {np.interp(5.6, d, X[:,1])-10.4:.2f}"); break
