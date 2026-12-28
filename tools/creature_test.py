# A creature's ragdoll on the old drive: its bones do not match the human simulation, so each target is a fixed step (about 0.28 m) out of reach. How much does the corpse jitter?
#   python3 creature_test.py <libdelirium_physics.so> <couple.so> <seed>
import sys; SEED=int(sys.argv[3]) if len(sys.argv)>3 else 1
import couple_test as H, numpy as np
from multiprocessing import Pool
L,f,fa=H.L,H.f,H.fa; rv,qm,qc=H.rv,H.qm,H.qc; FPS=100; N=8
V=[('as in v0.50',{}),('softer',dict(blend=25)),('learns the gap',dict(learn=.4)),('both',dict(blend=25,learn=.4)),('both, lets go',dict(blend=25,learn=.4,go=.5))]
def drive(s,dt):          # observe.cpp, DriveBodies
    p=s.p; L.nm_agent_step(s.a,s.w,f(dt)); X,QQ,av,aw=s.agent(); x,Q,v0,w0=s.st()
    if not hasattr(s,'gap'): s.gap=np.zeros((21,3)); s.k=1.
    jt=X+rv(QQ,np.array(s.la))+rv(QQ,s.mis); jn=x+rv(Q,np.array(s.la)); e=jt-jn; l=np.linalg.norm(e,axis=1); s.err=l.mean(); s.mx=l.max()
    if p.get('learn') and s.relaxed: s.gap+=(e-s.gap)*min(1,dt/p['learn'])
    e=e-s.gap; l=np.linalg.norm(e,axis=1); m=l.mean(); soft=max(.2,.857/m) if m>.857 else 1
    lin=e*np.minimum(1,.714/np.maximum(l,1e-9))[:,None]*soft/.06; n=np.linalg.norm(lin,axis=1); lin*=np.minimum(1,8/np.maximum(n,1e-9))[:,None]
    dq=qm(QQ,qc(Q)); dq[dq[:,3]<0]*=-1; sh=np.linalg.norm(dq[:,:3],axis=1); an=2*np.arctan2(sh,dq[:,3]); W=dq[:,:3]/np.maximum(sh,1e-6)[:,None]*(an*.4*soft/.06)[:,None]; n=np.linalg.norm(W,axis=1); W*=np.minimum(1,10/np.maximum(n,1e-9))[:,None]
    if p.get('go') and s.relaxed and (s.k<1 or (s.t>s.bal+1 and L.nm_agent_has_fallen(s.a))): s.k=max(0,s.k-dt/p['go'])
    b=(1-np.exp(-dt*p['blend']) if p.get('blend') else 1)*s.k
    s.setv(v0+(lin-v0)*b,w0+(W-w0)*b)
H.Run.old=drive
def job(a):
    (name,p),seed=a; R=np.random.default_rng(seed); an=R.uniform(0,6.28); d=np.array([np.cos(an),np.sin(an),0])
    H.CP.cb_mask(0x1FFFFF & ~(1<<0|1<<9|1<<13|1<<17))
    r=H.Run(dict(wall=0,v=d*1.2,dir=d,health=120,bal=1.4),'old',FPS,fat=2.0,limk=.5,p=dict(p,relax=.6)); g=R.normal(size=(21,3)); r.mis=g/np.linalg.norm(g,axis=1)[:,None]*.28; t0=None; down=None
    for i in range(7*FPS):
        x=r.frame()
        if r.relaxed and t0 is None: t0=r.t
        if t0 and down is None and x[12,2]<.5: down=r.t-t0
    v=np.array([l[0] for l in r.log]); J=np.sqrt((np.diff(np.diff(v,axis=0),axis=0)**2).sum(-1)).mean(1); s=np.linalg.norm(v,axis=-1).mean(1)
    return name,t0,9 if down is None else down,J[:130].mean(),J[-200:].mean(),s[-200:].mean(),max(l[2] for l in r.log)
if __name__=='__main__':
    with Pool(4,maxtasksperchild=1) as P: R=P.map(job,[(v,s) for s in range(SEED,SEED+N) for v in V],chunksize=1)
    for n,_ in V:
        q=np.array([r[1:] for r in R if r[0]==n]); m=np.nanmean(q,0); print(f'{n:16s} up {m[0]:.2f} s, down {m[1]:.2f} s later | jitter standing {m[2]:.3f}, corpse {m[3]:.3f} m/s a frame | corpse still moving at {m[4]:.3f} m/s | joints {q[:,5].max()*100:.1f} cm')
