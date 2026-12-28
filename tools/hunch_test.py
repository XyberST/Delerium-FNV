# A super mutant stands hunched, on bent knees. Does the simulation keep that stance while it staggers, and do its hands get to the wound? Also with the axes of its upper spine misread, as up to v0.54.
#   python3 hunch_test.py <libdelirium_physics.so> <couple.so> <seed>
import sys; SEED=int(sys.argv[3]); 
import stagger_test as S, creature_test as T, couple_test as H, numpy as np
from multiprocessing import Pool
L,f,fa=H.L,H.f,H.fa; FPS=100; N=8; rv,qm,qc=H.rv,H.qm,H.qc
def ax(a,deg): a=np.array(a,float); a/=np.linalg.norm(a); r=np.radians(deg)/2; return np.array([*(a*np.sin(r)),np.cos(r)])
def E(deg,a=(1,0,0),parts=(9,10)): e=np.tile([0,0,0,1.],(21,1)); e[list(parts)]=ax(a,deg); return e
def body(e): return H.shaped(H.fit,[r/T.K for r in T.RATIO],e)
def hunch(r,lean):       # crouch() bends knees and hips; then the back and neck curve forward joint by joint, and head up
    q=r.d.qpos.reshape(21,7); X=r.T0[:,:3]; fwd=1 if X[3,0]+X[6,0]>X[2,0]+X[5,0] else -1; S.crouch(r,r.p.get('low',.8)); X=q[:,:3].copy(); Q=q[:,[4,5,6,3]].copy()
    kids=lambda i:[j for j in range(21) if j==i or any(k==i for k in chain(j))]
    def chain(j):
        o=[]
        while j>=0: o.append(j); j=r.par[j]
        return o
    for i,a in ((7,lean/3),(8,lean/3),(9,lean/3),(12,-lean*.8)):
        J=X[i]+rv(Q[i],np.array(r.la[i])); a=np.array([0,np.sin(fwd*a/2),0,np.cos(a/2)])
        for k in kids(i): X[k]=J+rv(a,X[k]-J); Q[k]=qm(a,Q[k])
    q[:,:3]=X; q[:,3]=Q[:,3]; q[:,4:7]=Q[:,:3]; H.mujoco.mj_forward(r.M,r.d); r.T0[:,:3]=X; r.T0[:,3:7]=Q
    TZ=r.T0.copy(); o,z=r.read(X,Q); TZ[:,:3]=X/r.view+o; TZ[:,3:7]=z; L.nm_agent_set_zero_pose(r.a,fa(TZ),21)
Z=dict(E=E(60),E2=H.qm(E(60),E(80,(0,0,1))))
V=[('read right',dict()),('spine axes drift (v0.54)',Z),('trunk from its joints',dict(Z,trunk=1)),('... lift 0.3',dict(Z,trunk=1,lift=.3)),('... no lift',dict(Z,trunk=1,lift=0)),('a second drift (v0.54)',dict(E=E(60),E2=E(140))),('... from joints, lift 0.3',dict(E=E(60),E2=E(140),trunk=1,lift=.3))]
def job(a):
    k,seed=a; name,p=V[k]; R=np.random.default_rng(seed); S.roll[0]=int(R.integers(1,2**31)); C=H.C; pu,ti=C.c_float(),C.c_float(); nm=(C.c_char_p*16)(); v=(f*16)()
    for i in range(H.CP.cb_drama(f(1.5),nm,v,C.byref(pu),C.byref(ti))): L.nm_set_task_param(b'NMShot_Standing',b'*',nm[i],f(v[i]))
    if 'up' in p: L.nm_set_task_param(b'NMShot_Standing',b'*',b'shotUprightStiffness',f(p['up']))
    H.CP.cb_mask(0x1FFFFF & ~(1<<0|1<<9|1<<13|1<<17)); an=R.uniform(0,6.28); d=np.array([np.cos(an),np.sin(an),0]); gut=seed%2; S.told[0]=7 if gut else 10; S.hold[0]=False; e=p.get('E')
    cfg=list(T.CFG); pk=.77*pu.value; cfg[0]*=pk; cfg[1]*=pk
    r=H.Run(dict(wall=0,v=d*.6,dir=d,health=120,bal=1.6),'new',FPS,fat=1.6,limk=.8,p=dict(cfg=cfg,rate=60,relax=.6,real=T.MUTANT,view=T.K,body=body(None if p.get('trunk') else e),E=e,trunk=p.get('trunk')))
    r.lim[[1,4]]=2.1; r.lim[[2,5]]=2.4; hunch(r,.6); x,Q,_,_=r.st(); r.setv(np.tile(d*.6,(21,1)),np.zeros((21,3))); r.push_agent(np.tile(d*.6,(21,1)),np.zeros((21,3))); L.nm_agent_task_shot(r.a,r.w,None,S.told[0],fa(x[S.told[0]]/r.view),fa(d),f(120))
    tilt=lambda x:np.degrees(np.arccos(np.clip((x[11]-x[0])[2]/np.linalg.norm(x[11]-x[0]),-1,1))); feet=lambda x:x[0,2]-min(x[3,2],x[6,2])
    h0,t0=feet(x),tilt(x); hh=[]; tt=[]; hand=[]; lost=None; lift=p.get('lift',1)
    if p.get('E2') is not None: r.E=p['E2']; x0,Q0,V0,W0=r.st(); r.push_agent(V0,W0); TZ=r.T0.copy(); o,z=r.read(x0,Q0); TZ[:,:3]=x0/r.view+o; TZ[:,3:7]=z; L.nm_agent_set_zero_pose(r.a,fa(TZ),21)      # read otherwise than when the body was measured
    for i in range(int(1.6*FPS)):
        t=i/FPS; r.p['cfg'][14]=.6*lift*min(1,max(0,(1.6-t)/.5)); r.p['cfg'][15]=float(gut and t>.15)
        x=r.frame()
        if r.relaxed and lost is None: lost=t
        if lost is None and t>.4: hh.append(feet(x)); tt.append(tilt(x))
        if .5<t: w=x[8] if gut else x[10]; hand.append(min(np.linalg.norm(x[h]-w) for h in (16,20))/T.K)
    return k,lost or 1.6,h0,np.mean(hh) if hh else np.nan,t0,np.mean(tt) if tt else np.nan,np.mean(np.array(hand)<.3)*100,np.mean([l[4] for l in r.log])*70,max(l[2] for l in r.log)
if __name__=='__main__':
    with Pool(4,maxtasksperchild=1) as P: R=P.map(job,[(k,s) for s in range(SEED,SEED+N) for k in range(len(V))],chunksize=1)
    for k,(n,_) in enumerate(V):
        m=np.nanmean([q[1:] for q in R if q[0]==k],0); print(f'{n:24s} up {m[0]:.2f} s | hips {m[1]:.2f} -> {m[2]:.2f} m, trunk leans {m[3]:.0f} -> {m[4]:.0f} deg | hand at the wound {m[5]:.0f}% | {m[6]:.1f} units apart | joints {m[7]*100:.1f} cm')
