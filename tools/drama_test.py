# How much a dying body moves at each [Reactions] Strength (src/drama.h), in the stand-in engine of couple_test.py. Not part of the plugin.
# python3 tools/drama_test.py <libdelirium_physics.so> ./couple.so
from multiprocessing import Pool
import couple_test as H, numpy as np, ctypes as C
L=H.L;f=H.f;fa=H.fa
def P(n,v,t='NMShot_Standing'): L.nm_set_task_param(t.encode(),b'*',n.encode(),f(v))
def msg(a,w,name,**k):
    L.nm_msg_begin(a,name.encode())
    for q,v in k.items():
        if isinstance(v,bool): L.nm_msg_set_bool(a,q.encode(),int(v))
        elif isinstance(v,str): L.nm_msg_set_string(a,q.encode(),v.encode())
        else: L.nm_msg_set_float(a,q.encode(),f(v))
    return L.nm_msg_send(a,w)
def measure(sc,fps=120,T=6,cfg=None,hits=(),after=None,every=1,mode='new',fat=1.2,fatk=1,seeds=3):
    out=[]
    for sd in range(seeds):
        c=dict(sc);c['v']=np.array(sc['v'],float)+np.array([.1,-.1,0])*sd
        r=H.Run(c,mode,fps,fat=fat,limk=1.,p=dict(every=every,**(dict(cfg=cfg) if cfg else {}))); hs=list(hits); done=False
        for i in range(int(T*fps)):
            t=i/fps
            while hs and t>=hs[0][0]: hs[0][1](r); hs.pop(0)
            if after and not done and r.relaxed and t>r.bal+after[0]: after[1](r); done=True
            if after and done and t>r.bal+after[0]+after[2] and done!=2: msg(r.a,r.w,'stopAllBehaviours'); done=2
            r.frame()
        V=np.array([l[0] for l in r.log]);W=np.array([l[1] for l in r.log]);X=np.array([l[3] for l in r.log]); com=(V*r.m[None,:,None]).sum(1)/r.m.sum(); rel=np.linalg.norm(V-com[:,None],axis=-1)
        n=lambda a,b:slice(int(a*fps),int(b*fps)); ch=X[:,12]-X[:,0]; ang=np.degrees(np.arccos(np.clip(ch[:,2]/np.linalg.norm(ch,axis=1),-1,1)))
        J=np.linalg.norm(np.diff(V,2,axis=0),axis=-1).mean(1)*fps/44
        out.append([rel[n(0,1)].mean(),rel[n(1,2.5)].mean(),rel[n(3,5.5)].mean(),np.abs(W[n(0,1.5),10]).mean(),ang[n(.2,1.5)].max(),ang[n(.2,1.5)].std(),(X[:,12,2]>.9).sum()/fps,np.linalg.norm(X[int(1.5*fps),0,:2]-X[0,0,:2]),J.mean(),max(l[2] for l in r.log)*100,np.mean([l[4] for l in r.log])*100,np.linalg.norm(V,axis=-1).max()])
    m=np.mean(out,0); return 'limb motion 0-1s %.2f 1-2.5s %.2f 3-5.5s %.2f | chest spin %.2f | lean max %2.0f° sway %4.1f | up %.1fs moved %.2fm | jitter %.3f joints %.1fcm apart %.1fcm fastest %.0f'%tuple(m)
base=dict(wall=0,v=(0,1.0,0),dir=(0,1,0),health=120,bal=2.0)
def job(a):
    n,d,fps,hits,thro=a
    nm=(C.c_char_p*16)();v=(C.c_float*16)();pu,ti=C.c_float(),C.c_float(); k=H.CP.cb_drama(C.c_float(d),nm,v,C.byref(pu),C.byref(ti))
    for i in range(k): L.nm_set_task_param(b'NMShot_Standing',b'*',nm[i],C.c_float(v[i]))
    cfg=[18*pu.value,60*pu.value,.08,.12,1.5,6,.12,.5,.02,.1,.3,1,.5,.2,0,0,0]
    def rehit(part,s):
        def g(r):
            t=r.agent()[0][part]; L.nm_msg_begin(r.a,b'shot'); L.nm_msg_set_int(r.a,b'bodyPart',part); L.nm_msg_set_vec3(r.a,b'hitPoint',fa(t)); L.nm_msg_set_vec3(r.a,b'bulletVel',fa([0,300,0])); L.nm_msg_set_vec3(r.a,b'normal',fa([0,-1,0])); assert L.nm_msg_send(r.a,r.w)>=0; L.nm_agent_apply_impulse(r.a,part,fa(t),fa([0,5,0]))
        return g
    h=[(.3+.15*i,rehit([10,14,9,18][i%4],1)) for i in range(8)] if hits else []
    aft=(1.1,lambda r:(msg(r.a,r.w,'bodyFoetal',start=True,mask='ub',stiffness=11.,asymmetry=.3,dampingFactor=1.,backTwist=.3),msg(r.a,r.w,'pedalLegs',start=True,legStiffness=12.,pedalLeftLeg=True,pedalRightLeg=True,radius=.25,angularSpeed=6.,speedAsymmetry=.3)),2.5*ti.value) if thro else None
    b=dict(base,bal=2.0*ti.value); return f'{n:24s} '+measure(b,cfg=cfg,hits=h,after=aft,fps=fps,T=7)
J=[('v0.29, one shot',1,120,0,0)]+[(f'strength {d}, one shot',d,120,0,1) for d in (1.5,2)]+[('v0.29, burst',1,120,0,0)]+[(f'strength {d}, burst',d,fps,1,1) for d,fps in ((1,120),(1.5,45),(1.5,120),(1.5,165),(2,120),(2.5,120))]
if __name__=='__main__':
    with Pool(2,maxtasksperchild=1) as p:
        for r in p.imap(job,J,chunksize=1): print(r,flush=True)
