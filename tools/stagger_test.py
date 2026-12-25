# How long a dying body keeps its feet, how far it goes and how far it bends, in the stand-in engine of couple_test.py. Not part of the plugin.
# python3 tools/stagger_test.py <libdelirium_physics.so> ./couple.so [first seed] [a|b]
# Every variant gets the same made-up kills: a random direction, a random part kicked at 2-4.5 m/s (legs one time in two) and the whole body turning over at up to 2.5 rad/s, as the logs show.
from multiprocessing import Pool
import sys, couple_test as H, numpy as np, ctypes as C
L=H.L; f=H.f; fa=H.fa; FPS=60; BAL=2.5; T=2.5; N0=int(sys.argv[3]) if len(sys.argv)>3 else 0; N=40
# name, engine parameters on top of drama.h's, what kind of kill it is: speed it starts at, share of the made-up turn, range of the kick, a wall behind it, whole body thrown (health 1: v0.43's big gun)
K={'a':[('stumble 1.8 m/s',{},{}),('stumble 1.2 m/s',{},dict(drift=1.2)),('stumble 2.5 m/s',{},dict(drift=2.5)),('stumble 3.5 m/s',{},dict(drift=3.5)),('thrown 4.2 m/s',{},dict(drift=4.2,health=1))],
 'b':[('stumble',{},{}),('turning twice as fast',{},dict(turn=2)),('turning 3x',{},dict(turn=3)),('turning 3x, held to 2.5',{},dict(turn=3,cap=2.5)),('kicked 5-8 m/s',{},dict(kick=(5,8))),('kicked 8-12 m/s',{},dict(kick=(8,12)))]}[sys.argv[4] if len(sys.argv)>4 else 'a']
make=L.nm_agent_create; roll=[1]
def made(b,pos,yaw,seed): a=make(b,pos,yaw,f(roll[0]%997/997)); L.nm_agent_seed_tasks(C.c_void_p(a),C.c_uint32(roll[0])); return a
L.nm_agent_create=made      # the engine's dice differ from kill to kill, as in the game; left alone, a fresh process always rolls the same (lucky) ones
def job(a):
    (name,par,k),seed=a; k=dict(dict(drift=1.8,turn=1,kick=(2,4.5),health=120),**k); drift,turn=k['drift'],k['turn']; R=np.random.default_rng(seed); roll[0]=int(R.integers(1,2**31)); c_=C
    nm=(C.c_char_p*16)();v=(C.c_float*16)();pu,ti=C.c_float(),C.c_float(); n=H.CP.cb_drama(C.c_float(1.5),nm,v,C.byref(pu),C.byref(ti))
    for i in range(n): L.nm_set_task_param(b'NMShot_Standing',b'*',nm[i],C.c_float(v[i]))
    for k_,v_ in {**dict(shotMaxSteps=12),**par}.items(): L.nm_set_task_param(b'NMShot_Standing',b'*',k_.encode(),f(v_))
    an=R.uniform(0,2*np.pi); d=np.array([np.cos(an),np.sin(an),0]); part=int(R.integers(1,7) if R.random()<.5 else R.integers(7,21)); kick=R.uniform(*k['kick']); om=np.cross([0,0,1],d)*min(R.uniform(0,2.5)*turn,k.get('cap',99))
    r=H.Run(dict(wall=0,v=d*drift,dir=d,health=k['health'],bal=BAL if k['health']>1 else 0),'new',FPS,fat=1.2,p=dict(cfg=[18*pu.value,60*pu.value,.08,.12,1.5,6,.12,.5,.02,.1,.3,1,.5,.2]))
    x,Q,V,W=r.st(); V=V+d*kick*np.maximum(0,1-np.linalg.norm(x-x[part],axis=1)/.4)[:,None]; c=(x*r.m[:,None]).sum(0)/r.m.sum(); V=V+np.cross(om,x-c); W=W+om
    V=V-(V*r.m[:,None]).sum(0)/r.m.sum()+d*drift
    r.setv(V,W); r.push_agent(V,W); up=T; x0=x.copy(); lean=0
    for i in range(int(T*FPS)):
        r.frame(); x=r.st()[0]; t=(i+1)/FPS; c=x[12]-x[0]
        if t<.8: lean=max(lean,np.degrees(np.arccos(np.clip(c[2]/np.linalg.norm(c),-1,1))))
        if x[12,2]<.9 and up==T: up=t
        if up<T and t>up+.8: break
    return name,up,np.linalg.norm(x[0,:2]-x0[0,:2]),lean
if __name__=='__main__':
    J=[(k,s) for s in range(N0,N0+N) for k in K]
    with Pool(4,maxtasksperchild=1) as P: R=P.map(job,J,chunksize=1)          # a fresh process each: the engine's parameters and its dice are global
    b=np.array([q[1] for q in R if q[0]==K[0][0]])
    for k in K:
        r=np.array([q[1:] for q in R if q[0]==k[0]]); e=r[:,0]-b; print(f'{k[0]:20s} on its feet {r[:,0].mean():.2f} s ({e.mean():+.2f} +- {e.std()/len(e)**.5:.2f})  fell within 1 s {(r[:,0]<1).mean()*100:3.0f}%  moved {r[:,1].mean():.2f} m (most {r[:,1].max():.2f})  bends {r[:,2].mean():.0f} deg')
