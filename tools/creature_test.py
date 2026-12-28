# A super mutant's ragdoll (1.41 times a man) on the old drive, with the simulation at a man's size (up to v0.51) and stretched to fit. How well does it stand, and how much does the corpse jitter?
#   python3 creature_test.py <libdelirium_physics.so> <couple.so> <seed>
import sys; SEED=int(sys.argv[3]) if len(sys.argv)>3 else 1
import couple_test as H, numpy as np
from multiprocessing import Pool
L,f,fa=H.L,H.f,H.fa; rv,qm,qc=H.rv,H.qm,H.qc; FPS=100; N=8
NEW=dict(blend=25,learn=.4,go=.5)
CFG=[18,60,.08,.12,1.5,6,.12,.5,.02,.1,.3,1,.5,.2,.6,0,0]; ONE=dict(mode='new',rate=60,cfg=CFG)
K=1.29; RATIO=[1.29]*21      # a super mutant in the v0.52 log: thigh 1.41, shin 1.11, upper arm 1.34, forearm 1.38 of a man's (the spine is not known: 1.3)
for i,r in ((2,1.41),(5,1.41),(3,1.11),(6,1.11),(15,1.34),(19,1.34),(16,1.38),(20,1.38)): RATIO[i]=r
MUTANT=H.shaped(H.fit,RATIO); FITTED=H.shaped(H.fit,[r/K for r in RATIO])
V=[('v0.52',dict(NEW,real=MUTANT,view=K)),('one-body',dict(ONE,real=MUTANT,view=K)),('own+one-body',dict(ONE,real=MUTANT,view=K,body=FITTED)),('own, softer',dict(ONE,real=MUTANT,view=K,body=FITTED,cfg=CFG[:0]+[14,45]+CFG[2:])),('a man',ONE)]
def drive(s,dt):          # observe.cpp, DriveBodies
    p=s.p; L.nm_agent_step(s.a,s.w,f(dt)); X,QQ,av,aw=s.agent(); x,Q,v0,w0=s.st()
    if not hasattr(s,'gap'): s.gap=np.zeros((21,3)); s.k=1.
    jt=X+rv(QQ,s.sla)*s.view; jn=x+rv(Q,np.array(s.la)); e=jt-jn; l=np.linalg.norm(e,axis=1); s.err=l.mean(); s.mx=l.max()
    if p.get('learn') and s.relaxed: s.gap+=(e-s.gap)*min(1,dt/(1.5 if s.curl else p['learn']))
    e=e-s.gap; l=np.linalg.norm(e,axis=1); m=l.mean(); soft=max(.2,.857/m) if m>.857 else 1
    lin=e*np.minimum(1,.714/np.maximum(l,1e-9))[:,None]*soft/.06; n=np.linalg.norm(lin,axis=1); lin*=np.minimum(1,8/np.maximum(n,1e-9))[:,None]
    dq=qm(QQ,qc(Q)); dq[dq[:,3]<0]*=-1; sh=np.linalg.norm(dq[:,:3],axis=1); an=2*np.arctan2(sh,dq[:,3]); W=dq[:,:3]/np.maximum(sh,1e-6)[:,None]*(an*.4*soft/.06)[:,None]; n=np.linalg.norm(W,axis=1); W*=np.minimum(1,10/np.maximum(n,1e-9))[:,None]
    if p.get('go') and s.relaxed and not s.curl and s.t>s.bal+.4 and (s.k<1 or (s.t>s.bal+1 and L.nm_agent_has_fallen(s.a))): s.k=max(0,s.k-dt/p['go'])
    b=(1-np.exp(-dt*(p.get('soft',p['blend']) if s.relaxed else p['blend'])) if p.get('blend') else 1)*s.k
    s.setv(v0+(lin-v0)*b,w0+(W-w0)*b)
    if not hasattr(s,'hi'): s.hi=0
    s.hi=s.hi+1 if s.k>=1 and (s.err>.357 or (s.mx>.857 and s.err>.171)) else 0
    if s.hi>=3 and s.t-s.last>=.25: s.push_agent(av,aw,.75); s.hi=0; s.last=s.t; s.resyncs+=1
H.Run.old=drive
def s_view(p): return p.get('view',1)
def loose(r,a,b):      # how fast the joints bend, rad/s on average: low = stiff as a board
    ch=[i for i in range(21) if r.par[i]>=0]; pa=[r.par[i] for i in ch]; return np.mean([np.linalg.norm(l[1][ch]-l[1][pa],axis=1).mean() for l in r.log[a:b]])
def job(a):
    (name,p),seed=a; R=np.random.default_rng(seed); an=R.uniform(0,6.28); d=np.array([np.cos(an),np.sin(an),0])
    H.CP.cb_mask(0x1FFFFF & ~(1<<0|1<<9|1<<13|1<<17))
    r=H.Run(dict(wall=0,v=d*1.2,dir=d,health=120,bal=1.4),p.get('mode','old'),FPS,fat=2.0,limk=.5,p=dict(p,relax=.6)); r.curl=0; t0=None; down=None
    for i in range(8*FPS):
        if t0 and .35<r.t-t0<4.3 and i%60==0: L.nm_msg_begin(r.a,b'bodyFoetal'); L.nm_msg_set_bool(r.a,b'start',1); L.nm_msg_set_string(r.a,b'mask',b'fb'); L.nm_msg_set_float(r.a,b'stiffness',f(12 if i%120 else 6)); L.nm_msg_set_float(r.a,b'dampingFactor',f(1)); L.nm_msg_send(r.a,r.w); r.curl=1
        if t0 and r.t-t0>=4.3 and r.curl: L.nm_msg_begin(r.a,b'stopAllBehaviours'); L.nm_msg_send(r.a,r.w); r.curl=0
        r.busy=bool(r.curl)
        if p.get('cfg'): p['cfg'][14]=.6*min(1,max(0,(1.4-r.t)/.5)); r.p['cfg']=p['cfg']
        x=r.frame()
        if r.relaxed and t0 is None: t0=r.t
        if t0 and down is None and x[12,2]<.5*s_view(p): down=r.t-t0
    v=np.array([l[0] for l in r.log]); J=np.sqrt((np.diff(np.diff(v,axis=0),axis=0)**2).sum(-1)).mean(1); s=np.linalg.norm(v,axis=-1).mean(1)
    return name,t0,9 if down is None else down,J[:130].mean(),J[250:520].mean(),J[-200:].mean(),s[-200:].mean(),max(l[2] for l in r.log),np.mean([l[4] for l in r.log])*70,r.resyncs,loose(r,0,130),loose(r,140,240),loose(r,250,520),max(np.linalg.norm(l[0],axis=1).max() for l in r.log[3:])
def nth(a): return job((V[a[0]],a[1]))
if __name__=='__main__':
    with Pool(4,maxtasksperchild=1) as P: R=P.map(nth,[(v,s) for s in range(SEED,SEED+N) for v in range(len(V))],chunksize=1)
    for n,_ in V:
        q=np.array([r[1:] for r in R if r[0]==n]); m=np.nanmean(q,0); print(f'{n:16s} up {m[0]:.2f} s, down {m[1]:.2f} s later | jitter standing {m[2]:.3f}, curled up {m[3]:.3f}, corpse {m[4]:.3f} m/s a frame | corpse still moving at {m[5]:.3f} m/s | joints {q[:,6].max()*100:.1f} cm | {m[7]:.1f} units apart, {m[8]:.1f} resyncs | bends: standing {m[9]:.2f}, falling {m[10]:.2f}, curled {m[11]:.2f} rad/s | fastest part {q[:,12].max():.1f} m/s')
