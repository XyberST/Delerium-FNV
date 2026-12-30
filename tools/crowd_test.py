# Living characters and an active ragdoll (MakeWay in src/couple.cpp), in the stand-in engine of couple_test.py. Not part of the plugin.
# python3 tools/crowd_test.py <libdelirium_physics.so> ./couple.so
# Against a wall the body is meant to be walked through in the end ('inside' is not judged there).
# A living character is an upright cylinder that walks its own way whatever happens; the ragdoll must get out of it, stay in one piece, and never be pushed through a wall.
import sys, numpy as np, couple_test as H
CP=H.CP; RAD=.28
def path(x0,v,t0=0,stop=99): x0=np.array(x0,float); v=np.array(v,float); return lambda t:(x0+v*np.clip(t-t0,0,stop),v if t0<=t<t0+stop else v*0)
floor=dict(wall=0,v=(0,0,0),dir=(1,0,0),health=1)
S={'thrown at someone standing':(dict(floor,v=(5,0,1)),3,[path((1.6,0,0),(0,0,0))]),
   'stumbles into someone':(dict(floor,v=(1.8,0,0),health=120,bal=2),4,[path((1.0,0.05,0),(0,0,0))]),
   'walked through, standing':(dict(floor,health=120,bal=2),4,[path((-2,0,0),(1.6,0,0),0,3)]),
   'walked through, lying':(floor,6,[path((-4,0,0),(1.6,0,0),1.5)]),
   'run through, lying':(floor,5,[path((-9,0.1,0),(4.5,0,0),1)]),
   'stood on':(floor,6,[path((0,0,3),(0,0,-3),2,1)]),
   'two people':(dict(floor,health=120,bal=2),5,[path((-2.5,0,0),(1.6,0,0)),path((2.5,.1,0),(-1.6,0,0))]),
   'pressed into a wall':(dict(floor,wall=1,v=(3,0,0)),6,[path((-2,0,0),(1.6,0,0),0.5,2.3)]),
   'run into a wall':(dict(floor,wall=1,v=(3,0,0)),5,[path((-6,0,0),(4.5,0,0),0.5,1.7)])}
def run(sc,T,who,fps,on):
    r=H.Run(sc,'new',fps,fat=2.0,limk=.5,p=dict(rate=60)); has=np.array([not (1<<i)&(1|1<<9|1<<13|1<<17) for i in range(21)]); deep=[]; speed=0; over=0;
    z0=min(r.T0[3,2],r.T0[6,2])-.05
    for k in range(int(T*fps)):
        W=[p(r.t) for p in who]; CP.cb_walkers(H.fa([[*(a+[0,0,z0]),*v,1.8,RAD] for a,v in W]) if on else H.fa([0]*8),len(W) if on else 0)
        x=r.frame(); d=0
        for a,v in W:
            q=x-(a+[0,0,z0]); h=np.hypot(q[:,0],q[:,1]); m=has&(q[:,2]>-.1)&(q[:,2]<1.8); d=max(d,(RAD-h[m]).max() if m.any() else 0)
        deep.append(max(0,d)); V=r.log[-1][0]; speed=max(speed,np.linalg.norm(V.mean(0)))
    CP.cb_walkers(H.fa([0]*8),0); d=np.array(deep); X=np.array([l[3] for l in r.log])
    return dict(inside=(d>.12).mean()*T,deepest=d.max(),sep=max(l[2] for l in r.log),speed=speed,wall=X[:,has,0].max(),end=np.linalg.norm(r.log[-1][0],axis=1).mean(),far=np.abs(X).max(),moved=getattr(r,'moved',0),stuck=CP.cb_stuck(r.cb))
def job(a):
    k,fps,on,seed=a; CP.cb_stuck.restype=H.C.c_float; CP.cb_stuck.argtypes=[H.P]; CP.cb_mask(0x1FFFFF&~(1|1<<9|1<<13|1<<17)); sc,T,who=S[k]; y=(seed-1)*.12
    sc=dict(sc,v=(sc['v'][0],sc['v'][1]+y,sc['v'][2])); return a,run(sc,T,who,fps,on)
if __name__=='__main__':
    from multiprocessing import Pool
    J=[(k,fps,on,s) for k in S for fps,on in ((60,0),(30,1),(60,1),(120,1),(240,1)) for s in range(3)]; bad=0; R={}
    with Pool() as p:
        for (k,fps,on,s),m in p.imap(job,J): R.setdefault((k,fps,on),[]).append(m)
    for (k,fps,on),ms in R.items():
        sc=S[k][0]; m={a:(np.mean if a in('inside','speed','end') else max)([x[a] for x in ms]) for a in ms[0]}; ok=not on or ((sc['wall'] or m['inside']<.6) and m['sep']<.12 and m['speed']<7 and m['far']<14 and (not sc['wall'] or m['wall']<2.05)); bad+=not ok
        print('ok  ' if ok else 'FAIL',f'{k:27s} {fps:3d} fps','on ' if on else 'off',' '.join(f'{a} {b:.2f}' for a,b in m.items()))
    print(bad,'failed'); sys.exit(bad>0)
