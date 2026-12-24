# How long a dying body keeps its feet, how far it goes and how far it bends after a hit of a given kind, in the stand-in engine of couple_test.py. Not part of the plugin.
# python3 tools/stagger_test.py <libdelirium_physics.so> ./couple.so
from multiprocessing import Pool
import sys, couple_test as H, numpy as np, ctypes as C
L=H.L; f=H.f; fa=H.fa; FPS=60; BAL=2.5; T=3.0
def job(a):
    name,drift,jerk,health,part,seed=a
    nm=(C.c_char_p*16)();v=(C.c_float*16)();pu,ti=C.c_float(),C.c_float(); n=H.CP.cb_drama(C.c_float(1.5),nm,v,C.byref(pu),C.byref(ti))
    for i in range(n): L.nm_set_task_param(b'NMShot_Standing',b'*',nm[i],C.c_float(v[i]))
    L.nm_set_task_param(b'NMShot_Standing',b'*',b'shotMaxSteps',f(12))
    an=seed*np.pi/4+.2; d=np.array([np.cos(an),np.sin(an),0]); p=dict(cfg=[18*pu.value,60*pu.value,.08,.12,1.5,6,.12,.5,.02,.1,.2])
    r=H.Run(dict(wall=0,v=d*drift,dir=d,health=health,bal=BAL if health>1 else 0),'new',FPS,fat=1.2,p=p)
    x,Q,V,W=r.st(); w=np.maximum(0,1-np.linalg.norm(x-x[part],axis=1)/.5); V=V+d*jerk*w[:,None]
    if health>1: V=V-(d*jerk*w[:,None]*r.m[:,None]).sum(0)/r.m.sum()      # bends and twists it, moves it nowhere
    r.setv(V,W); r.push_agent(V,W); up=T; x0=x.copy(); lean=0
    for i in range(int(T*FPS)):
        r.frame(); x=r.st()[0]; t=(i+1)/FPS; c=x[12]-x[0]
        if t<.8: lean=max(lean,np.degrees(np.arccos(np.clip(c[2]/np.linalg.norm(c),-1,1))))
        if x[12,2]<.9 and up==T: up=t
    return name,up,np.linalg.norm(x[0,:2]-x0[0,:2]),lean
if __name__=='__main__':
    K=[('v0.41 stumble',1.8,0,120),('v0.43 big gun: thrown',4.2,2,1)]+[(f'drift {a} jerk {b}',a,b,120) for a,b in ((1.5,0),(1.2,0),(.9,0),(1.5,1),(1.2,1),(1.2,2),(.9,2),(.9,3),(.6,3))]
    J=[(n,a,b,h,pt,s) for n,a,b,h in K for pt in (10,8,14) for s in range(8)]
    with Pool() as P: R=P.map(job,J,chunksize=4)
    for n,*_ in K:
        r=np.array([q[1:] for q in R if q[0]==n]); print(f'{n:24s} on its feet {r[:,0].mean():.2f} s (fell within 1 s: {(r[:,0]<1).mean()*100:3.0f}%)  moved {r[:,1].mean():.2f} m (most {r[:,1].max():.2f})  bends {r[:,2].mean():.0f} deg')
