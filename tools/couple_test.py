# Stand-in for the game: a MuJoCo ragdoll of loose bodies held by joints, fatter than Delirium's, with its own floor/wall contacts. Compares ways of coupling Delirium to it.
# 'old' is the drive up to v0.28 (DriveBodies), 'new' is src/couple.cpp itself, 'none' a free ragdoll. Not part of the plugin.
# g++ -O2 -std=c++17 -shared -fPIC -Isrc src/couple.cpp tools/couple_capi.cpp -o couple.so && python3 tools/couple_test.py <libdelirium_physics.so> ./couple.so      (pip install mujoco numpy)
import ctypes as C, numpy as np, mujoco, sys, os
D=os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','data','')
L=C.CDLL(os.path.abspath(sys.argv[1])); P=C.c_void_p; f=C.c_float
for n in 'nm_world_create nm_build_from_character nm_build_remap nm_agent_create'.split(): getattr(L,n).restype=P
def fa(x): x=np.asarray(x,np.float32).ravel(); return (f*len(x))(*x)
assert L.nm_init_character_file((D+'skyrim_character.json').encode())>=0
base=P(L.nm_build_from_character(open(D+'skyrim_character.json','rb').read()))
J0=[float(v) for v in open(D+'fnv_joints.txt').read().split()]
rots=[]
for i in range(21):
    p,q=(f*3)(),(f*4)(); L.nm_build_part_frame(base,i,p,q); rots+=q[:]
fit=P(L.nm_build_remap(base,fa(J0),fa(rots),C.c_uint32(0x1FFFFF)))
N=21
def frame(b,i): p,q=(f*3)(),(f*4)(); L.nm_build_part_frame(b,i,p,q); return np.array(p[:]),np.array(q[:])
def shaped(b,ratio,E=None):     # E: how far each part's axes are misread; the same body with other bone lengths: ratio[i] stretches the way from the parent's joint to joint i (observe.cpp, CreatureFit)
    J=[]; R=[]; O=[]
    for i in range(21):
        m,r,h,par=f(),f(),f(),C.c_int32(); L.nm_build_part_info(b,i,C.byref(m),C.byref(r),C.byref(h),C.byref(par)); o=(f*3)(); L.nm_build_part_joint(b,i,o); o=np.array(o[:]); O.append(o)
        w=o-O[par.value] if par.value>=0 else o; w=w if E is None or par.value<0 else rv(R[par.value],rv(qc(E[par.value]),rv(qc(R[par.value]),w))); J.append(o*ratio[0] if par.value<0 else J[par.value]+w*ratio[i]); R.append(frame(b,i)[1])
    return P(L.nm_build_remap(b,fa(J),fa(R),C.c_uint32(0)))
CP=C.CDLL(os.path.abspath(sys.argv[2])); CP.cb_new.restype=P; CP.cb_step.restype=f; CP.cb_helped.restype=C.c_float; CP.cb_helped.argtypes=[C.c_void_p]; CP.cb_strength.restype=f; CP.cb_strength.argtypes=[P]; CP.cb_weaken.argtypes=[P,f]
def qm(a,b):
    ax,ay,az,aw=a.T; bx,by,bz,bw=b.T
    return np.stack([aw*bx+ax*bw+ay*bz-az*by,aw*by-ax*bz+ay*bw+az*bx,aw*bz+ax*by-ay*bx+az*bw,aw*bw-ax*bx-ay*by-az*bz],-1)
def qc(a): return a*np.array([-1,-1,-1,1])
def rv(q,v): u=q[...,:3]; t=2*np.cross(u,v); return v+q[...,3:]*t+np.cross(u,t)
BOX=[((2.1,0,1.5),(0.1,4,1.5))]   # a wall whose face is at x=2
def world_for(scene):
    w=P(L.nm_world_create()); L.nm_world_add_floor(w,f(0),f(0),f(-12 if scene.get('blind') else 0),f(12))
    if scene.get('blind'): return w
    if scene['wall']:
        x=2.0; v=[[x,-4,0],[x,4,0],[x,4,3],[x,-4,3]]; t=(C.c_uint32*6)(0,2,1,0,3,2)
        assert L.nm_world_add_mesh(w,fa(v),4,t,2,None)==0
    return w
DEF={}
class Run:
    def __init__(s,scene,mode,fps=44,fat=1.6,massmul=1.0,p=None,limk=1.0):
        s.p=dict(DEF,**(p or {})); s.lim=np.full(N,.9)*limk; s.lim[[7,8,9,10,11,12]]=.35*limk; s.lim[[1,4]]=1.2*limk; s.lim[[2,5,15,19]]=1.6*limk; s.lim[[14,18]]=1.5*limk; s.lim[[3,6]]=.6*limk
        s.mode=mode; s.dt=1/fps; s.w=world_for(scene); rb=s.p.get('real') or fit; s.a=P(L.nm_agent_create(rb,fa([0,0,0]),f(0),f(0.3))); s.t=0      # real: the build the game's body is made of; body: the one the simulation runs
        tr=(f*147)(); L.nm_agent_get_part_transforms(s.a,tr,21); T=np.array(tr).reshape(21,7).astype(float); s.T0=T; size=s.p.get('size',1); s.view=s.p.get('view',1); T[:,:3]*=size      # size: the real body next to a man; view: how much the simulation's metres are stretched to fit it
        s.par=[];s.joint=[];s.m=[]; geo=[]
        low=1e9
        for i in range(N):
            m,r,h,par=f(),f(),f(),C.c_int32(); L.nm_build_part_info(rb,i,C.byref(m),C.byref(r),C.byref(h),C.byref(par)); piv=(f*3)(); jp=C.c_int32(); L.nm_agent_get_joint(s.a,i,C.byref(jp),piv,(f*4)(),(f*3)(),None)
            s.par.append(par.value); s.joint.append(np.array(piv[:])*size); s.m.append(m.value*(massmul if i%3 else 1)); geo.append((r.value*fat*size,h.value*size))
            a=abs(rv(T[i,3:7],np.array([0,1.0,0]))[2])*h.value; low=min(low,T[i,2]-(a+r.value*fat)*size)
        s.m=np.array(s.m); s.up=-low; s.I=np.array([max(1e-4,s.m[i]*(geo[i][0]**2*.4+geo[i][1]**2/3)) for i in range(N)]); s.es=[]; scene_low=low
        b=''
        for i in range(N):
            r,h=geo[i]; x=T[i]; 
            b+=f'<body name="p{i}" pos="{x[0]} {x[1]} {x[2]}" quat="{x[6]} {x[3]} {x[4]} {x[5]}"><joint type="free" damping="0.03"/><geom type="{"capsule" if h>1e-3 else "sphere"}" size="{r} {h}" euler="90 0 0" mass="{s.m[i]}" contype="1" conaffinity="2" friction="0.8 0.01 0.001" solref="0.01 1"/></body>'
        e=''
        for i in range(N):
            if s.par[i]>=0:
                l=rv(qc(T[i,3:7]),s.joint[i]-T[i,:3]); e+=f'<connect body1="p{i}" body2="p{s.par[i]}" anchor="{l[0]} {l[1]} {l[2]}" solref="0.01 1"/>'
        W=''.join(f'<geom type="box" pos="{c[0]} {c[1]} {c[2]}" size="{z[0]} {z[1]} {z[2]}" contype="2" conaffinity="1" friction="0.8" solref="0.01 1"/>' for c,z in (BOX if scene['wall'] else []))
        s.SUB=max(1,round(s.dt*480)); xml=f'<mujoco><option timestep="{s.dt/s.SUB}" iterations="60" integrator="implicitfast"/><worldbody><geom type="plane" pos="0 0 {min(low,0)}" size="30 30 .1" contype="2" conaffinity="1" friction="0.8" solref="0.01 1"/>{W}{b}</worldbody><equality>{e}</equality></mujoco>'
        s.M=mujoco.MjModel.from_xml_string(xml); s.d=mujoco.MjData(s.M); mujoco.mj_forward(s.M,s.d)
        s.la=[rv(qc(T[i,3:7]),s.joint[i]-T[i,:3]) for i in range(N)]; s.lp=[rv(qc(T[s.par[i],3:7]),s.joint[i]-T[s.par[i],:3]) if s.par[i]>=0 else None for i in range(N)]
        s.sla=np.array(s.la)/s.view; s.slp=[None if a is None else a/s.view for a in s.lp]; s.E=np.array(s.p.get('E') if s.p.get('E') is not None else [[0,0,0,1.]]*N)      # E: the plugin reads part i's axes turned by this
        if s.p.get('real'):                # joints of the simulated body in its own parts, and how far its part centres are from the real ones
            sb=s.p.get('body') or fit; L.nm_agent_destroy(s.a); s.a=P(L.nm_agent_create(sb,fa([0,0,0]),f(0),f(0.3))); q=(f*147)(); L.nm_agent_get_part_transforms(s.a,q,21); B=np.array(q).reshape(21,7).astype(float)
            for i in range(N):
                piv=(f*3)(); jp=C.c_int32(); L.nm_agent_get_joint(s.a,i,C.byref(jp),piv,(f*4)(),(f*3)(),None); piv=np.array(piv[:]); s.sla[i]=rv(qc(B[i,3:7]),piv-B[i,:3])
                if s.par[i]>=0: s.slp[i]=rv(qc(B[s.par[i],3:7]),piv-B[s.par[i],:3])
        v=np.zeros((N,3)); v[:]=scene['v']; w0=np.zeros((N,3)); s.setv(v,w0)
        s.push_agent(v,w0)
        TZ=T.copy(); o,q=s.read(T[:,:3],T[:,3:7]); TZ[:,:3]=TZ[:,:3]/s.view+o; TZ[:,3:7]=q; L.nm_agent_set_zero_pose(s.a,fa(TZ),21)
        L.nm_agent_task_shot(s.a,s.w,None,10,fa(TZ[10,:3]),fa(scene['dir']),f(scene['health']))
        s.bal=scene.get('bal',0); s.relaxed=s.bal==0; s.resyncs=0; s.last=-9; s.err=0;s.mx=0; s.armed=True; s.ef=0; s.log=[]; s.acc=0
    def read(s,x,Q):         # what the plugin reads: how far the simulated part centres are from the real ones, and the parts' rotations
        q=qm(Q,s.E)
        if s.p.get('trunk'):      # the trunk's from its joints (src/frames.h)
            at=x/s.view+rv(Q,np.array(s.la)/s.view); at[0]=x[0]/s.view; o=(f*20)()
            if CP.cb_trunk(fa(at),o):
                F=np.array(o[:]).reshape(5,4)
                if not hasattr(s,'man'): s.man=qm(qc(F),Q[[0,7,8,9,10]])
                q[[0,7,8,9,10]]=qm(F,s.man)
        return rv(Q,np.array(s.la)/s.view)-rv(q,s.sla),q
    def st(s):
        q=s.d.qpos.reshape(N,7); v=s.d.qvel.reshape(N,6); Q=q[:,[4,5,6,3]]; return q[:,:3].copy(),Q.copy(),v[:,:3].copy(),rv(Q,v[:,3:])
    def setv(s,v,w):
        Q=s.d.qpos.reshape(N,7)[:,[4,5,6,3]]; z=s.d.qvel.reshape(N,6); z[:,:3]=v; z[:,3:]=rv(qc(Q),w)
    def push_agent(s,v,w,keep=1):
        x,Q,_,_=s.st(); o,q=s.read(x,Q); L.nm_agent_set_part_states(s.a,fa(np.concatenate([x/s.view+o,q,v*keep/s.view+np.cross(w*keep,o),w*keep],1)),21)
    def agent(s):
        tr=(f*147)(); L.nm_agent_get_part_transforms(s.a,tr,21); T=np.array(tr).reshape(21,7).astype(float); v=np.zeros((N,3)); w=np.zeros((N,3)); a,b=(f*3)(),(f*3)()
        for i in range(N): L.nm_agent_get_part_velocity(s.a,i,a,b); v[i]=a[:]; w[i]=b[:]
        return T[:,:3]*s.view,T[:,3:7],v*s.view,w
    def frame(s):
        dt=s.dt; s.t+=dt
        if not s.relaxed and (s.t>=s.bal or L.nm_agent_has_fallen(s.a)):
            s.relaxed=True
            L.nm_msg_begin(s.a,b'stayUpright'); L.nm_msg_set_bool(s.a,b'start',0); L.nm_msg_send(s.a,s.w); rp=s.p.get('relax',1)
            if rp: L.nm_msg_begin(s.a,b'shotRelax'); L.nm_msg_set_float(s.a,b'relaxPeriod',f(rp)); L.nm_msg_send(s.a,s.w)
        if s.mode=='old': s.old(dt)
        elif s.mode=='new': s.new(dt)
        for _ in range(s.SUB): s.limits(); mujoco.mj_step(s.M,s.d)
        x,Q,v,w=s.st(); sep=[np.linalg.norm(x[i]+rv(Q[i],s.la[i])-x[s.par[i]]-rv(Q[s.par[i]],s.lp[i])) for i in range(N) if s.par[i]>=0]
        s.log.append((v,w,max(sep),x,s.err)); return x
    def limits(s):   # the game's own joint limits: a cone around the starting pose, held at the velocity level
        x,Q,v,w=s.st(); ch=np.array([i for i in range(N) if s.par[i]>=0]); pa=np.array(s.par)[ch]; h=s.dt/s.SUB
        rel=qm(qc(Q[pa]),Q[ch]); r0=qm(qc(s.T0[pa,3:7]),s.T0[ch,3:7]); d=qm(rel,qc(r0)); d[d[:,3]<0]*=-1
        sh=np.linalg.norm(d[:,:3],axis=1); an=2*np.arctan2(sh,d[:,3]); ax=rv(Q[pa],d[:,:3]/np.maximum(sh,1e-6)[:,None]); lim=s.lim[ch]
        sp=((w[ch]-w[pa])*ax).sum(1); ex=an-lim; need=np.where(ex>0,np.maximum(0,sp+np.minimum(ex*.2/h,4)),0)[:,None]*ax
        I=s.I; a=I[pa]/(I[pa]+I[ch]); np.add.at(w,ch,-need*a[:,None]); np.add.at(w,pa,need*(1-a)[:,None]); s.setv(v,w)
    def new(s,dt):   # src/couple.cpp itself
        if not hasattr(s,'cb'):
            s.cb=P(CP.cb_new((C.c_int32*21)(*s.par),fa([a if a is not None else [0,0,0] for a in s.slp]),fa(s.sla))); s.n=0; s.acc2=0
        s.n+=1; s.acc2+=dt; back=0; every=s.p.get('every',1)
        rate=s.p.get('rate')      # as observe.cpp does it: the engine steps once that much time has gathered
        if (s.acc2>=1/rate-1e-9 or s.n<=2) if rate else (s.n%every==0 or s.n<=2): L.nm_agent_step(s.a,s.w,f(s.acc2)); back=s.acc2; s.acc2=0
        X,QQ,av,aw=s.agent(); x,Q,v,w=s.st(); k=s.view; A=fa(np.concatenate([X/k,QQ,av/k,aw],1)); o,q=s.read(x,Q); B=fa(np.concatenate([x/k+o,q,v/k+np.cross(w,o),w],1)); wr=f()
        cfg=s.p.get('cfg'); assert cfg is None or len(cfg)==17; CP.cb_gravity(f(9.81/k)); s.err=CP.cb_step(s.cb,fa(cfg) if cfg else None,A,B,f(dt),f(back),int(s.relaxed and not getattr(s,'busy',False)),int(s.n<=1),C.byref(wr)); s.mx=wr.value
        b=np.array(B).reshape(21,13); bw=b[:,10:13].astype(float); s.setv((b[:,7:10].astype(float)-np.cross(bw,o))*k,bw)
        if back: L.nm_agent_set_part_states(s.a,A,21)
        m=CP.cb_moved(s.cb)
        if back and m!=getattr(s,'moved',0):      # put somewhere else: the engine keeps its old contacts and would pull it straight back, so they are dropped first (far away, nothing around)
            s.moved=m; s.void=getattr(s,'void',None) or P(L.nm_world_create()); U=np.array(A).reshape(21,13); Z=U.copy(); Z[:,2]+=500; Z[:,7:]=0
            for z in (Z,U): L.nm_agent_set_part_states(s.a,fa(z),21); L.nm_agent_step(s.a,s.void,f(1/240))
            L.nm_agent_set_part_states(s.a,A,21)
    def old(s,dt):
        L.nm_agent_step(s.a,s.w,f(dt)); X,QQ,av,aw=s.agent(); x,Q,v,w=s.st()
        cfg=s.p.get('cfg')
        if cfg and (cfg[15] or cfg[16]): A=fa(np.concatenate([X,QQ,av,aw],1)); CP.cb_alone(A,f(dt),f(cfg[15]),f(cfg[16])); L.nm_agent_set_part_states(s.a,A,21)      # a gut-shot creature
        jt=X+rv(QQ,np.array(s.la)); jn=x+rv(Q,np.array(s.la)); e=jt-jn; l=np.linalg.norm(e,axis=1); soft=max(.2,.857/s.err) if s.err>.857 else 1
        lin=e*np.minimum(1,.714/np.maximum(l,1e-9))[:,None]*soft/.06; n=np.linalg.norm(lin,axis=1); lin*=np.minimum(1,8/np.maximum(n,1e-9))[:,None]
        dq=qm(QQ,qc(Q)); dq[dq[:,3]<0]*=-1; sh=np.linalg.norm(dq[:,:3],axis=1); an=2*np.arctan2(sh,dq[:,3]); W=dq[:,:3]/np.maximum(sh,1e-6)[:,None]*(an*.4*soft/.06)[:,None]; n=np.linalg.norm(W,axis=1); W*=np.minimum(1,10/np.maximum(n,1e-9))[:,None]
        s.setv(lin,W); s.err=l.mean(); s.mx=l.max()
        hi=s.err>.357 or (s.mx>.857 and s.err>.171)
        if s.err<.214 and s.mx<.514: s.armed=True
        if hi and s.armed:
            s.ef+=1
            if s.ef>=3 and s.t-s.last>=.25: _,_,av,aw=s.agent(); s.push_agent(av,aw,.75); s.ef=0; s.last=s.t; s.resyncs+=1; s.armed=False
        elif not hi: s.ef=0
def metrics(r):
    V=np.array([l[0] for l in r.log]); dt=r.dt; A=np.diff(V,axis=0); J=np.diff(A,axis=0)   # jitter: velocity reversals frame to frame
    n=len(V); late=slice(n//2,None); jit=np.sqrt((J[late]**2).sum(-1)).mean(); rev=((A[1:]*A[:-1]).sum(-1)<0)[late].mean(); slow=np.linalg.norm(V[-40:],axis=-1).mean()
    sep=np.array([l[2] for l in r.log]); x=r.log[-1][3]; mx=max(l[3][:,0].max() for l in r.log); ph=min(l[3][:,2].min() for l in r.log)
    return f'jitter {jit:5.2f} m/s/frame  joints apart max {sep.max()*100:5.1f} avg {sep.mean()*100:4.1f} cm  end speed {slow:5.2f}  apart from sim (end) {np.mean([l[4] for l in r.log[-40:]])*100:5.1f} cm pelvis {x[0].round(2)} head z {x[12,2]:.2f}  resyncs {r.resyncs}'
S={'stand+collapse':dict(wall=0,v=(0,.5,0),dir=(0,1,0),health=120,bal=1.5),
   'thrown on floor':dict(wall=0,v=(4,0,1.5),dir=(1,0,0),health=1),
   'thrown at wall':dict(wall=1,v=(7,0,1.5),dir=(1,0,0),health=1),
   'stumble at wall':dict(wall=1,v=(2.5,0,0),dir=(1,0,0),health=120,bal=1.5)}
SB={k+' blind':dict(v,blind=1) for k,v in S.items() if k!='stumble at wall'}
if __name__=='__main__':
    CP.cb_mask(0x1FFFFF & ~(1<<0|1<<9|1<<13|1<<17))   # the game has no body for the pelvis, the clavicles and one spine part
    bad=0
    for k,sc in list(S.items())+list(SB.items()):
        for m in ('none','old','new'):
            for fps in ((44,) if m!='new' else (30,44,60,144)):
                r=Run(sc,m,fps,fat=2.0,limk=.5)
                for _ in range(int(5*fps)): r.frame()
                far=max(np.abs(l[3]).max() for l in r.log); ok=m!='new' or (far<9 and max(l[2] for l in r.log)<.12 and np.mean([l[4] for l in r.log])<.35); bad+=not ok
                print('ok  ' if ok else 'FAIL',f'{k:24s} {m:4s} {fps:3d}',metrics(r),flush=True)
    print(bad,'failed'); sys.exit(bad>0)
