# CreatureFit (observe.cpp) in Python: a mutant-shaped body in a fallen pose is measured, and the body built from that must have the same joints. python3 creature_fit_test.py <libdelirium_physics.so> <couple.so>
import couple_test as H, numpy as np, sys
L,f,C,fa,P,rv,qc=H.L,H.f,H.C,H.fa,H.P,H.rv,H.qc; R=np.random.default_rng(3); bad=0
def joints(b):
    o=(f*3)(); J=[]; F=[]; par=[]
    for i in range(21):
        m,r,h,p=f(),f(),f(),C.c_int32(); L.nm_build_part_info(b,i,C.byref(m),C.byref(r),C.byref(h),C.byref(p)); par.append(p.value); L.nm_build_part_joint(b,i,o); J.append(np.array(o[:])); F.append(H.frame(b,i))
    return np.array(J),F,par
for n in range(6):
    mut=H.shaped(H.fit,list(R.uniform(.7,1.6,21))); a=P(L.nm_agent_create(mut,fa([0,0,0]),f(0),f(.3))); w=P(L.nm_world_create()); L.nm_world_add_floor(w,f(0),f(0),f(0),f(20))
    for _ in range(40+20*n): L.nm_agent_step(a,w,f(1/60))
    t=(f*147)(); L.nm_agent_get_part_transforms(a,t,21); T=np.array(t).reshape(21,7).astype(float); at=np.zeros((21,3))
    for i in range(21): piv=(f*3)(); jp=C.c_int32(); L.nm_agent_get_joint(a,i,C.byref(jp),piv,(f*4)(),(f*3)(),None); at[i]=piv[:]
    at[0]=T[0,:3]; J0,F0,par=joints(H.fit); now=J0.copy()
    for i in range(1,21): p=par[i]; now[i]=now[p]+rv(F0[p][1],rv(qc(T[p,3:7]),at[i]-at[p]))
    b=P(L.nm_build_remap(H.fit,fa(now),fa([q for _,q in F0]),C.c_uint32(0))); J1,F1,_=joints(b); Jm,Fm,_=joints(mut)
    e1=np.abs(J1-now).max(); e2=max(abs(np.linalg.norm(J1[i]-J1[par[i]])-np.linalg.norm(Jm[i]-Jm[par[i]])) for i in range(1,21)); e3=max(np.abs(rv(qc(F1[i][1]),J1[i]-F1[i][0])-rv(qc(Fm[i][1]),Jm[i]-Fm[i][0])).max() for i in range(21))
    ok=e1<1e-3 and e2<.01 and e3<.01; bad+=not ok; print('ok  ' if ok else 'FAIL',f'joints where asked: {e1*1000:.2f} mm; lengths off by {e2*1000:.1f} mm; part centres off by {e3*1000:.1f} mm')
sys.exit(bad>0)
