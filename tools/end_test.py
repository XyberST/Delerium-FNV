# How a dying body ends, on the stand-in of couple_test.py: the collapse once its strength is gone, a gut shot's foetal curl, a body without a head.
#   python3 end_test.py <libdelirium_physics.so> <couple.so> <seed> <group>
import sys; GROUP=sys.argv[4]; SNAP=None; sys.argv[4]='m'
import stagger_test as S, couple_test as H, numpy as np
from multiprocessing import Pool
L,f,fa=H.L,H.f,H.fa; K=12.0; FPS=120; N=12; SEED=int(sys.argv[3])
def msg(r,name,**k):
    L.nm_msg_begin(r.a,name.encode())
    for n,v in k.items():
        n=n.encode()
        if isinstance(v,bool): L.nm_msg_set_bool(r.a,n,int(v))
        elif isinstance(v,int): L.nm_msg_set_int(r.a,n,v)
        elif isinstance(v,str): L.nm_msg_set_string(r.a,n,v.encode())
        else: L.nm_msg_set_float(r.a,n,f(v))
    if L.nm_msg_send(r.a,r.w)<0: b=H.C.create_string_buffer(256); L.nm_last_error(b,256); raise SystemExit(f'{name}: {b.value}')
def act(r,a,v):
    if a=='curl': msg(r,'bodyFoetal',start=True,mask=v or 'fb',stiffness=K*.9,asymmetry=.3,dampingFactor=1.0,backTwist=.3)
    if a=='tight': msg(r,'bodyFoetal',start=True,mask='fb',stiffness=float(v),asymmetry=.15,dampingFactor=1.0,backTwist=.15)
    if a=='gut': msg(r,'shot',reachForWound=True,timeBeforeReachForWound=.05,grabHoldTime=float(v or 3),bodyPart=8,bodyStiffness=K)
    if a=='pedal': msg(r,'pedalLegs',start=True,backPedal=False,legStiffness=float(v or K),pedalLeftLeg=True,pedalRightLeg=True,radius=.25,angularSpeed=6.0,pedalOffset=0.0,speedAsymmetry=.3)
    if a=='hands': r.p['cfg'][15]=float(v)
    if a=='tuck': r.p['cfg'][16]=float(v)
    if a=='pulse': msg(r,'bodyFoetal',start=True,mask='fb',stiffness=float(v[0]),asymmetry=float(v[1]),dampingFactor=1.0,backTwist=float(v[2]),randomSeed=int(v[3]))
    if a=='stop': msg(r,'stopAllBehaviours')
    if a=='knees':
        msg(r,'setStiffness',mask='lb',bodyStiffness=2.5,damping=1.0); msg(r,'injury',part=2,amount=1.0); msg(r,'injury',part=5,amount=1.0); r.p['cfg'][14]=0
    if a=='lean': msg(r,'leanInDirection',start=True,leanAmount=float(v))
# name: balance time, relax period (None: the message was never sent, as up to v0.49), script; times from the moment its strength is gone, or from the start with 's'
OLDGUT=[('e',.3,'curl',0),('e',2.5-1.6,'stop',0)]
def pain(T=5,start=.35,lo=6,hi=13,lean=0,fade=1,hands=1,tuck=1):
    R=np.random.default_rng(5); s=[('s',.15,'hands',hands),('e',start,'stop',0)]+([('s',.3,'lean',lean)] if lean else []); t=start+.02; k=0
    while t<T-.3: g=1-fade*.5*t/T; s.append(('e',t,'pulse',((hi if k%2==0 else lo)*g,.5,R.uniform(-1.5,1.5),R.integers(1,9999)))); t+=R.uniform(.35,.8); k+=1
    return s+[('e',T,'stop',0),('e',T,'hands',0),('e',start,'tuck',tuck),('e',T,'tuck',0)]
G={'collapse':[(f'relax {r}',1.2,r,[]) for r in (None,.3,.6,1,1.5)],
   'creature':[('old drive, chest',1.6,.6,[]),('old drive, gut',1.3,.6,pain())],
   'headless':[(f'{b} s, relax {r}',b,r,[]) for b,r in ((.25,None),(.25,.12),(.8,.3),(.8,.6))],
   'gut':[('as in v0.49',1.6,None,OLDGUT),('v0.50',1.3,.6,pain())]}[GROUP]
def job(a):
    (name,bal,rel,script),seed=a; R=np.random.default_rng(seed); S.roll[0]=int(R.integers(1,2**31)); cr=R.random()<.4; pu,ti=H.C.c_float(),H.C.c_float(); nm=(H.C.c_char_p*16)(); v=(f*16)()
    for i in range(H.CP.cb_drama(f(1.5),nm,v,H.C.byref(pu),H.C.byref(ti))): L.nm_set_task_param(b'NMShot_Standing',b'*',nm[i],f(v[i]))
    an=R.uniform(0,2*np.pi); d=np.array([np.cos(an),np.sin(an),0]); S.told[0]=8 if GROUP in ('gut','creature') else 10; S.hold[0]=False
    r=H.Run(dict(wall=0,v=d*1.2,dir=d,health=120,bal=bal),'old' if GROUP=='creature' else 'new',FPS,fat=1.2,p=dict(cfg=[18*pu.value,60*pu.value,.08,.12,1.5,6,.12,.5,.02,.1,.3,1,.5,.2,.6,0,0],rate=60,relax=rel))
    if GROUP in ('gut','creature'): r.lim[[1,4]]=2.1; r.lim[[2,5]]=2.4      # hips and knees that bend as far as a man's (the stand-in's usual hips stop at 70 degrees)
    if cr: S.crouch(r,.75)
    x,Q,V,W=r.st(); r.setv(V,W); r.push_agent(V,W); L.nm_agent_task_shot(r.a,r.w,None,S.told[0],fa(x[8]),fa(d),f(120))
    todo=sorted(script,key=lambda q:q[1]); t0=None; down=None; curl=[]; hand=[]; side=[]; ang=[]; mv=[]; vz=0; endt=None; px=x
    last=max([q[1] for q in script if q[0]=='e'],default=0)
    for i in range(int(8*FPS)):
        t=(i+1)/FPS
        if r.relaxed and t0 is None: t0=t
        for q in list(todo):
            if t>=q[1] if q[0]=='s' else (t0 is not None and t-t0>=q[1]): act(r,q[2],q[3]); todo.remove(q)
        r.busy=bool(todo) and t0 is not None; r.p['cfg'][14]=0 if r.p['cfg'][14]==0 else .6*min(1,max(0,(bal-t)/.5))
        x=r.frame(); v=(x-px)*FPS; px=x
        if t0 and down is None:
            vz=max(vz,-v[12,2])
            if x[12,2]<.45: down=t-t0
        if t0 and down is not None and down+.8<t-t0<max(3,last): curl.append((np.linalg.norm(x[2]-x[9])+np.linalg.norm(x[5]-x[9]))/2); hand.append(min(np.linalg.norm(x[h]-x[p]) for h in (16,20) for p in (0,7,8))); mv.append(np.linalg.norm(v,axis=1).mean()); q=x[14]-x[18]; side.append(abs(q[2])/np.linalg.norm(q)>.5); u=x[10]-x[0]; ang.append(np.mean([np.degrees(np.arccos(np.clip(u@(x[k+1]-x[k])/np.linalg.norm(u)/np.linalg.norm(x[k+1]-x[k]),-1,1))) for k in (1,4)]))
        if SNAP is not None: SNAP.append((t,t0,x))
        if t0 and t-t0>max(3,last)+.5: break
    j=max(q[2] for q in r.log)
    return name,t0 or 9,down if down is not None else 9,vz,np.mean(curl) if curl else np.nan,np.mean(np.array(hand)<.22)*100 if hand else np.nan,np.mean(mv) if mv else np.nan,j,x[12,2],np.mean(side)*100 if side else np.nan,np.mean(ang) if ang else np.nan
if __name__=='__main__':
    with Pool(4,maxtasksperchild=1) as P: R=P.map(job,[(g,s) for s in range(SEED,SEED+N) for g in G],chunksize=1)
    for g in G:
        r=np.array([q[1:] for q in R if q[0]==g[0]]); m=np.nanmean(r,0)
        print(f'{g[0]:22s} up {m[0]:.2f} s | down after {np.median(r[:,1]):.2f} s (longest {r[:,1].max():.2f}), head falls at {m[2]:.1f} m/s | shins to chest {m[3]:.2f} m, hand on belly {m[4]:.0f}%, moves {m[5]:.2f} m/s, on its side {m[8]:.0f}%, thigh to back {m[9]:.0f} deg (180 = straight) | joints {r[:,6].max()*100:.1f} cm')
