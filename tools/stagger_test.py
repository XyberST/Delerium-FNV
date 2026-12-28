# How long a dying body keeps its feet, how far it goes and how far it bends, in the stand-in engine of couple_test.py. Not part of the plugin.
# python3 tools/stagger_test.py <libdelirium_physics.so> ./couple.so [first seed] [a|b|c|d]
# Every variant gets the same made-up kills: a random direction, a random part kicked at 2-4.5 m/s (legs one time in two) and the whole body turning over at up to 2.5 rad/s, as the logs show.
from multiprocessing import Pool
import sys, couple_test as H, numpy as np, ctypes as C
L=H.L; f=H.f; fa=H.fa; FPS=60; BAL=2.5; T=2.5; N0=int(sys.argv[3]) if len(sys.argv)>3 else 0; N=32
# name, engine parameters on top of drama.h's, what kind of kill it is: speed it starts at, share of the made-up turn, range of the kick, a wall behind it, whole body thrown (health 1: v0.43's big gun)
G=dict(fps=120,limp=.06,game=4.2,turn=1.8)      # as the v0.46 log has it: limp for 30-60 ms while the game's own kick carries it at 4-5 m/s and turns it at up to 4.4 rad/s
M=dict(G,rate=60); W=dict(M,push=.4,lift=.5)      # W: a game whose bodies are harder to hold up than the stand-in's
C0=dict(M,hold=.6)
K={'m':[('standing',{},C0),('crouched 0.75',{},dict(C0,crouch=.75)),('crouched 0.55',{},dict(C0,crouch=.55)),('hard',{},dict(W,hold=.6)),('hard, crouched 0.75',{},dict(W,hold=.6,crouch=.75))],
 'n':[(f'{n}, held {h}',{},dict(C0,hold=h,**c)) for h in (.35,.6,1) for n,c in (('standing',{}),('crouched 0.75',dict(crouch=.75)))],
 'k':[('120 fps',{},M),('slow motion',{},dict(M,fps=330)),('hard',{},W),('hard, slow motion',{},dict(W,fps=330))],
 'l':[('120 fps, held',{},dict(M,hold=1)),('slow motion, held',{},dict(M,fps=330,hold=1)),('hard, held',{},dict(W,hold=1)),('hard, slow, held',{},dict(W,fps=330,hold=1)),('hard, half held',{},dict(W,hold=.5))],
 'j':[('118 fps, rate 120',{},dict(G,fps=118,rate=120)),('124 fps, rate 120',{},dict(G,fps=124,rate=120)),('330 fps, rate 120',{},dict(G,fps=330,rate=120)),('330 fps, rate 60',{},dict(G,fps=330,rate=60)),('60 fps',{},dict(G,fps=60,rate=120))],
 'i':[('as in game',{},G),('slow motion',{},dict(G,fps=360,every=3)),('slow, step each frame',{},dict(G,fps=360)),('80% of the lift',{},dict(G,lift=.8)),('60% of the lift',{},dict(G,lift=.6))],
 'h':[('as in game',{},G),('knocked at 0.02 s',{},dict(G,knock=(.02,))),('knocked, foot',{},dict(G,knock=(.02,),told=3)),('jolted 0.8 m/s',{},dict(G,jolt=.8)),('told: foot',{},dict(G,told=3))],
 'f':[('as in game',{},G),('up again',{},dict(G,again=1)),('held upright 10',{},dict(G,assist=10)),('held upright 25',{},dict(G,assist=25)),('both, 25',{},dict(G,again=1,assist=25))],
 'g':[('as in game',{},G),('limp 30 ms',{},dict(G,limp=.03)),('no speed left',{},dict(G,drift=.8)),('no turn left',{},dict(G,left=0)),('no turn, 0.8 m/s',{},dict(G,left=0,drift=.8))],
 'e':[('60 fps',{},{}),('120 fps',{},dict(fps=120)),('limp 35 ms first',{},dict(fps=120,limp=.035)),('limp 70 ms first',{},dict(fps=120,limp=.07)),('limp 120 ms first',{},dict(fps=120,limp=.12))],
 'c':[('told: chest',{},{}),('told: belly',{},dict(told=8)),('told: foot',{},dict(told=3)),('told: thigh',{},dict(told=1)),('told: hand',{},dict(told=16))],
 'd':[('chest, no pelvis body',{},dict(mask=0x1FFFFF&~(1|1<<13|1<<17|1<<9))),('foot, no pelvis body',{},dict(told=3,mask=0x1FFFFF&~(1|1<<13|1<<17|1<<9))),('foot, no leg collapse',dict(shotTimeBeforeCollapseWoundLeg=9),dict(told=3))],
 'a':[('stumble 1.8 m/s',{},{}),('stumble 1.2 m/s',{},dict(drift=1.2)),('stumble 2.5 m/s',{},dict(drift=2.5)),('stumble 3.5 m/s',{},dict(drift=3.5)),('thrown 4.2 m/s',{},dict(drift=4.2,health=1))],
 'b':[('stumble',{},{}),('turning twice as fast',{},dict(turn=2)),('turning 3x',{},dict(turn=3)),('turning 3x, held to 2.5',{},dict(turn=3,cap=2.5)),('kicked 5-8 m/s',{},dict(kick=(5,8))),('kicked 8-12 m/s',{},dict(kick=(8,12)))]}[sys.argv[4] if len(sys.argv)>4 else 'a']
make=L.nm_agent_create; roll=[1]
def made(b,pos,yaw,seed): a=make(b,pos,yaw,f(roll[0]%997/997)); L.nm_agent_seed_tasks(C.c_void_p(a),C.c_uint32(roll[0])); return a
L.nm_agent_create=made      # the engine's dice differ from kill to kill, as in the game; left alone, a fresh process always rolls the same (lucky) ones
shot=L.nm_agent_task_shot; told=[10]
hold=[False]
L.nm_agent_task_shot=lambda a,w,n,part,at,d,h: 0 if hold[0] else shot(a,w,n,told[0],at,d,h)      # the part the engine is told was hit
def upright(r,most,dt):      # turns the whole body back towards upright about its middle, never harder than 'most' rad/s2
    x,Q,V,W=r.st(); c=(x*r.m[:,None]).sum(0)/r.m.sum(); y=x-c; m=(V*r.m[:,None]).sum(0)/r.m.sum(); I=((y*y).sum(1)*r.m).sum(); t=(np.cross(y,V-m)*r.m[:,None]).sum(0)*1.5/I; t[2]=0
    b=x[11]-(x[3]+x[6])/2; b=b/np.linalg.norm(b); ax=np.cross(b,[0,0,1]); a=ax*40-t*9; a[2]=0; n=np.linalg.norm(a); a=a*min(1,most/max(n,1e-6))*dt; r.setv(V+np.cross(a,y),W+a)
def crouch(r,to):      # the pose of a man who was shot while crouching: knees bent, feet where they were, trunk leaning forward a little
    q=r.d.qpos.reshape(21,7); T=r.T0.copy(); X=T[:,:3]; Q=T[:,3:7]; par=r.par; J=[None]*21; drop=X[0,2]-to*X[0,2]/.95
    def turn(parts,piv,ang):
        a=np.array([0,np.sin(ang/2),0,np.cos(ang/2)])
        for i in parts: X[i]=piv+H.rv(a,X[i]-piv); Q[i]=H.qm(a,Q[i])
    y=[np.array(r.joint[i]) for i in range(21)]
    X0=X.copy()
    fwd=1 if X[3,0]+X[6,0]>X[2,0]+X[5,0] else -1
    for t,s_,f_ in ((1,2,3),(4,5,6)):
        hip,knee,ank=y[t],y[s_],y[f_]; a,b=np.linalg.norm(knee-hip),np.linalg.norm(ank-knee); D=max(.2,np.linalg.norm(ank-hip)-drop); A=np.arccos(np.clip((a*a+D*D-b*b)/(2*a*D),-1,1)); B=np.arccos(np.clip((b*b+D*D-a*a)/(2*b*D),-1,1))
        foot=X[f_].copy(),Q[f_].copy(); hip2=hip-[0,0,drop]; X[t]-=[0,0,drop]; X[s_]-=[0,0,drop]; turn([t,s_],hip2,-fwd*A); k2=hip2+H.rv(np.array([0,np.sin(-fwd*A/2),0,np.cos(A/2)]),knee-hip); turn([s_],k2,fwd*(A+B)); X[f_],Q[f_]=foot
    up=[0]+list(range(7,21)); X[up]-=[0,0,drop]; turn(list(range(7,21)),X[0].copy(),fwd*.35)
    q[:,:3]=X; q[:,3]=Q[:,3]; q[:,4:7]=Q[:,:3]; H.mujoco.mj_forward(r.M,r.d)
def job(a):
    (name,par,k),seed=a; k=dict(dict(drift=1.8,turn=1,kick=(2,4.5),health=120),**k); drift,turn=k['drift'],k['turn']; R=np.random.default_rng(seed); roll[0]=int(R.integers(1,2**31)); c_=C
    nm=(C.c_char_p*16)();v=(C.c_float*16)();pu,ti=C.c_float(),C.c_float(); n=H.CP.cb_drama(C.c_float(1.5),nm,v,C.byref(pu),C.byref(ti))
    for i in range(n): L.nm_set_task_param(b'NMShot_Standing',b'*',nm[i],C.c_float(v[i]))
    for k_,v_ in {**dict(shotMaxSteps=12),**par}.items(): L.nm_set_task_param(b'NMShot_Standing',b'*',k_.encode(),f(v_))
    an=R.uniform(0,2*np.pi); d=np.array([np.cos(an),np.sin(an),0]); part=int(R.integers(1,7) if R.random()<.5 else R.integers(7,21)); kick=R.uniform(*k['kick']); om=np.cross([0,0,1],d)*min(R.uniform(0,2.5)*turn,k.get('cap',99))
    H.CP.cb_mask(C.c_uint(k.get('mask',0x1FFFFF))); told[0]=k.get('told',10); FPS=k.get('fps',60); hold[0]=k.get('limp',0)>0
    r=H.Run(dict(wall=0,v=d*drift,dir=d,health=k['health'],bal=BAL if k['health']>1 else 0),'new',FPS,fat=1.2,p=dict(cfg=[18*pu.value*k.get('push',1),60*pu.value*k.get('push',1),.08,.12,1.5,6,.12,.5,.02,.1,.3,1,.5,.2,k.get('hold',0),0,0],every=k.get('every',1),rate=k.get('rate')))
    if k.get('crouch'): crouch(r,k['crouch'])
    x,Q,V,W=r.st(); V=V+d*kick*np.maximum(0,1-np.linalg.norm(x-x[part],axis=1)/.4)[:,None]; c=(x*r.m[:,None]).sum(0)/r.m.sum(); V=V+np.cross(om,x-c); W=W+om
    V=V-(V*r.m[:,None]).sum(0)/r.m.sum()+d*drift
    r.setv(V,W)
    if k.get('game'): r.setv(V+d*(k['game']-drift),W)
    if hold[0]:                                                           # the game's ragdoll is on its own for a few frames before Delirium starts from the pose it is in by then
        for _ in range(round(k['limp']*480)): r.limits(); H.mujoco.mj_step(r.M,r.d)
        hold[0]=False; x,Q,V,W=r.st(); m=(V*r.m[:,None]).sum(0)/r.m.sum(); h=np.linalg.norm(m[:2]); V=V-np.array([m[0],m[1],0])*(1-min(1,drift/max(h,1e-6)))
        c=(x*r.m[:,None]).sum(0)/r.m.sum(); m=(V*r.m[:,None]).sum(0)/r.m.sum(); y=x-c; I=((y*y).sum(1)*r.m).sum(); t=(np.cross(y,V-m)*r.m[:,None]).sum(0)*1.5/I; q=np.linalg.norm(t); cut=t*(1-min(1,k.get('left',2.5)/max(q,1e-6))); V=V-np.cross(cut,y); W=W-cut
        r.setv(V,W); L.nm_agent_set_zero_pose(r.a,fa(np.concatenate([x,Q],1)),21); r.push_agent(V,W); L.nm_agent_task_shot(r.a,r.w,None,10,fa(x[10]),fa(d),f(k['health']))
    r.push_agent(V,W); up=T; x0=x.copy(); lean=0; again=0; low=1; hold_t=0; pz=[x[0,2]]; er=[]; el=0
    for i in range(int(T*FPS)):
        if hasattr(r,'cb') and any(abs(i/FPS-q)<.5/FPS for q in k.get('knock',())): H.CP.cb_weaken(r.cb,f(.1))
        if k.get('jolt') and i==2: x,Q,V,W=r.st(); r.setv(V-d*k['jolt'],W)      # what the game does to it from outside
        r.frame(); x=r.st()[0]
        if 'lift' in k: x,Q,V,W=r.st(); r.setv(V-np.array([0,0,9.81])*(1-k['lift'])/FPS,W)      # the game pulls harder than the plugin reckons
        low=min(low,H.CP.cb_strength(r.cb)); g=min(np.linalg.norm(x[h]-x[p_]) for h in (16,20) for p_ in (8,9,10)); hold_t+=(g<.2 and .3<(i+1)/FPS)/FPS
        if r.relaxed and k.get('again') and i/FPS<BAL-.4 and x[0,2]>.55 and again<4:      # lost its balance but still up: another try
            again+=1; r.relaxed=False; L.nm_agent_task_shot(r.a,r.w,None,10,fa(x[10]),fa(d*0),f(120))
        if k.get('assist') and not r.relaxed: upright(r,k['assist'],1/FPS); x=r.st()[0]
        t=(i+1)/FPS; c=x[12]-x[0]; er.append(r.err); el=0 if r.relaxed else t
        if abs(t-.5)<.6/FPS: pz.append(x[0,2])
        if t<.8: lean=max(lean,np.degrees(np.arccos(np.clip(c[2]/np.linalg.norm(c),-1,1))))
        if (r.relaxed if k.get('crouch') or sys.argv[4] in 'mn' else x[12,2]<.9) and up==T: up=t; pz.append(x[0,2])
        if up<T and t>up+.8: break
    if sys.argv[4] in 'mn': print(f'{name:20s} up {up:.2f} pelvis {pz[0]:.2f} '+' '.join(f'{z:.2f}' for z in pz[1:3])+f' apart {np.mean(er[:int(FPS*.5)])*70:.1f} units lifted {H.CP.cb_helped(r.cb)/up:.1f} m/s2',flush=True)
    return name,up,np.linalg.norm(x[0,:2]-x0[0,:2]),lean,hold_t,low
if __name__=='__main__':
    J=[(k,s) for s in range(N0,N0+N) for k in K]
    with Pool(4,maxtasksperchild=1) as P: R=P.map(job,J,chunksize=1)          # a fresh process each: the engine's parameters and its dice are global
    b=np.array([q[1] for q in R if q[0]==K[0][0]])
    for k in K:
        r=np.array([q[1:] for q in R if q[0]==k[0]]); e=r[:,0]-b; print(f'{k[0]:20s} on its feet {r[:,0].mean():.2f} s ({e.mean():+.2f} +- {e.std()/len(e)**.5:.2f})  fell within 1 s {(r[:,0]<1).mean()*100:3.0f}%  moved {r[:,1].mean():.2f} m (most {r[:,1].max():.2f})  bends {r[:,2].mean():.0f} deg  hand on the belly or chest {r[:,3].mean():.2f} s  weakest push {r[:,4].mean():.2f}')
