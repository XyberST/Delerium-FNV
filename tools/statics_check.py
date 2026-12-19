# Checks src/statics.cpp against the game's own code: builds shapes in memory, asks FalloutNV.exe's functions (in a CPU emulator) for their triangles and bounds, and compares.
# python3 statics_check.py <FalloutNV.exe 1.4.0.525> <compiled tools/statics_test>      (pip install unicorn pefile)
import pefile, struct, subprocess, sys, random, math, tempfile, os
from unicorn import *
from unicorn.x86_const import *
pe = pefile.PE(sys.argv[1], fast_load=True); img = pe.get_memory_mapped_image(); B = 0x400000
BASE, SIZE, STK = 0x20000000, 0x400000, 0x30000000
mem = bytearray(SIZE); top = [0x100]
def al(n, a=16): top[0] = (top[0] + a - 1) // a * a; p = top[0]; top[0] += n; return BASE + p
def w(a, f, *v): struct.pack_into('<' + f, mem, a - BASE, *v)
def vec(a, v, q=0.0): w(a, '4f', *v, q)
uc = Uc(UC_ARCH_X86, UC_MODE_32); uc.mem_map(B, (len(img) + 0xFFF) & ~0xFFF); uc.mem_write(B, bytes(img)); uc.mem_map(BASE, SIZE); uc.mem_map(STK, 0x20000); uc.mem_map(0x40000000, 0x1000)
uc.reg_write(UC_X86_REG_CR4, 0x600)
def call(fn, this, *args):
    sp = STK + 0x10000
    for a in reversed(args): sp -= 4; uc.mem_write(sp, struct.pack('<f', a) if isinstance(a, float) else struct.pack('<I', a & 0xFFFFFFFF))
    sp -= 4; uc.mem_write(sp, struct.pack('<I', 0x40000000)); uc.reg_write(UC_X86_REG_ESP, sp); uc.reg_write(UC_X86_REG_ECX, this)
    try: uc.emu_start(fn, 0x40000000, count=2000000)
    except UcError as e: raise SystemExit(f'emulated call {fn:#x} stopped at {uc.reg_read(UC_X86_REG_EIP):#x}: {e}; eax {uc.reg_read(UC_X86_REG_EAX):#x} ecx {uc.reg_read(UC_X86_REG_ECX):#x} esp {uc.reg_read(UC_X86_REG_ESP):#x}')
    return uc.reg_read(UC_X86_REG_EAX)
def rd(a, f): return struct.unpack('<' + f, uc.mem_read(a, struct.calcsize('<' + f)))
def vfn(o, slot): return rd(rd(o, 'I')[0] + 4 * slot, 'I')[0]
random.seed(5); R = random.uniform
def rotm():
    q = [random.gauss(0, 1) for _ in range(4)]; n = math.sqrt(sum(i * i for i in q)); x, y, z, s = [i / n for i in q]
    return [(1-2*(y*y+z*z), 2*(x*y+z*s), 2*(x*z-y*s)), (2*(x*y-z*s), 1-2*(x*x+z*z), 2*(y*z+x*s)), (2*(x*z+y*s), 2*(y*z-x*s), 1-2*(x*x+y*y))]
def xf(a, c, t): [vec(a + 16 * i, c[i]) for i in range(3)]; vec(a + 48, t, 1.0)
def app(c, t, v): return tuple(c[0][i]*v[0] + c[1][i]*v[1] + c[2][i]*v[2] + t[i] for i in range(3))
def shape(vt, n): s = al(n); w(s, 'IHH', vt, n, 1); return s
def packed(scale):
    s = shape(0x10C755C, 0xC0); w(s + 0x10, 'I', 0x10C753C); d = al(0x40); w(s + 0x84, 'I', d); vec(s + 0x90, scale); w(s + 0x80, 'f', 0.0); w(s + 0xA0, 'f', 0.0)
    nv, nt = 40, 30; pv = al(nv * 12); pt = al(nt * 8); sub = al(24)
    for i in range(nv): w(pv + 12 * i, '3f', R(-3, 3), R(-3, 3), R(-3, 3))
    for i in range(nt): a = random.sample(range(nv), 3); w(pt + 8 * i, '4H', *a, 0)
    w(d, 'I', 0x10C740C); w(d + 8, 'II', nt, nv); w(d + 0x10, 'H', 1); w(d + 0x14, 'II', pt, pv); w(d + 0x24, 'I', sub); w(sub, 'III', 1, nv, 0); return s
def strips():
    s = shape(0x10C75C4, 0xC0); w(s + 0x10, 'I', 0x10C75A4); vec(s + 0x80, (1.0, 1.0, 1.0)); arr = al(8); w(s + 0x98, 'III', arr, 1, 1); d = al(0x60); w(arr, 'II', d, 1)
    nv = 20; pv = al(nv * 12); [w(pv + 12 * i, '3f', R(-20, 20), R(-20, 20), R(-20, 20)) for i in range(nv)]; L = [7, 5]; pp = al(24); w(pp, '12H', *[random.randrange(nv) for _ in range(12)]); pl = al(4); w(pl, '2H', *L)
    w(d + 0x20, 'I', pv); w(d + 0x40, 'HxxH', sum(l - 2 for l in L), 2); w(d + 0x48, 'II', pl, pp); return s
def field():
    f = shape(0x10C853C, 0x70); n = 9; w(f + 0x10, 'ii', n, n); vec(f + 0x20, (1.5, 1.0, 1.25)); pv = al(n * n * 12); [w(pv + 12 * i, '3f', 0, 0, R(-1, 1)) for i in range(n * n)]; w(f + 0x60, 'Iif', pv, n - 1, 0.25)
    c = shape(0x10CE390, 0x40); w(c + 0x10, 'I', 0x10CE370); w(c + 0x18, 'I', f); t = shape(0x10CE404, 0x30); w(t + 0x18, 'I', c); return t
def box(): s = shape(0x10C70B4, 0x30); w(s + 0x10, 'f', 0.05); vec(s + 0x20, (R(.2, 2), R(.2, 2), R(.2, 2))); return s
def capsule(): s = shape(0x10CE25C, 0x40); w(s + 0x10, 'f', 0.3); vec(s + 0x20, (R(-2, 2), R(-2, 2), R(-2, 2))); vec(s + 0x30, (R(-2, 2), R(-2, 2), R(-2, 2))); return s
def hull():
    h = (R(.3, 2), R(.3, 2), R(.3, 2)); c = (R(-1, 1), R(-1, 1), R(-1, 1)); s = shape(0x10D0FC4, 0x70); vec(s + 0x20, h); vec(s + 0x30, c); rv = al(96); pl = al(96)
    P = [[c[k] + (h[k] if i >> k & 1 else -h[k]) for k in range(3)] for i in range(8)]
    for b in range(2):
        for k in range(3): w(rv + 48 * b + 16 * k, '4f', *[P[4 * b + j][k] for j in range(4)])
    for i in range(6): k = i // 2; g = 1 if i & 1 else -1; n = [0, 0, 0]; n[k] = g; vec(pl + 16 * i, n, -(g * c[k] + h[k]))
    w(s + 0x40, 'IIII', rv, 2, 2, 8); w(s + 0x54, 'III', pl, 6, 6); return s
def wrap(vt, child, at, n): s = shape(vt, n); w(s + at, 'I', child); return s
def lst(ch): s = shape(0x10CC3D8, 0x80); w(s + 0x10, 'I', 0x10CC3B8); a = al(16 * len(ch)); [w(a + 16 * i, 'II', c, 1) for i, c in enumerate(ch)]; w(s + 0x18, 'III', a, len(ch), len(ch)); w(s + 0x50, '8I', 0xFFFFFFFF & ~2, *[0xFFFFFFFF] * 7); return s
hkw = al(0x200); w(hkw, 'I', 0x10C3BC4); isl = al(0x80); w(isl, 'I', 0x10CCF28); w(hkw + 0x20, 'I', isl); cases = []
def add(name, s, kind): cases.append((name, s, kind))
add('packed mesh', wrap(0x10CA330, packed((1, 1, 1)), 0x34, 0x50), 'mesh'); add('packed mesh, scaled', wrap(0x10D0DAC, packed((1.5, 1.5, 1.5)), 0x34, 0x40), 'mesh')
add('strip mesh', strips(), 'mesh'); add('terrain', field(), 'mesh'); add('box', box(), 'aabb'); add('capsule', capsule(), 'loose'); add('hull', hull(), 'aabb')
t = wrap(0x10CC41C, box(), 0x14, 0x70); xf(t + 0x30, rotm(), (1, 2, 3)); add('transform', t, 'aabb'); t = wrap(0x10D102C, hull(), 0x18, 0x60); xf(t + 0x20, rotm(), (1, -2, 3)); add('convex transform', t, 'aabb')
t = wrap(0x10D0E5C, box(), 0x18, 0x30); vec(t + 0x20, (2, 1, -1)); add('convex translate', t, 'aabb'); kids = [box(), hull(), box()]; add('list with a disabled child', lst(kids), 'list')
ents = []; X = []
for name, s, kind in cases:
    b = al(0x220); c, t = rotm(), (R(-50, 50), R(-50, 50), R(-50, 50)); w(b, 'I', 0x10C7888); w(b + 0x10, 'I', s); w(b + 0x2C, 'I', 1); xf(b + 0xF0, c, t); ents.append(b); X.append((c, t))
ea = al(4 * len(ents)); w(ea, f'{len(ents)}I', *ents); w(isl + 0x48, 'III', ea, len(ents), len(ents)); blob = bytes(mem); uc.mem_write(BASE, blob)
tmp = tempfile.mkdtemp(); open(tmp + '/blob', 'wb').write(blob); fails = 0
K = rd(0x12682C8, 'f')[0]; buf = al(0x200); tb = al(0x40); ab = al(0x20)
if not 0 < K < 10: uc.mem_write(0x12682C8, struct.pack('<f', 1 / 7)); K = 1 / 7
for i, (name, s, kind) in enumerate(cases):
    r = subprocess.run([sys.argv[2], tmp + '/blob', hex(BASE), hex(hkw), str(i), hex(isl), repr(K)], capture_output=True, text=True); mine = [tuple(float(q) for q in l.split()) for l in r.stdout.split('\n') if l]
    c, t = X[i]
    if kind == 'mesh':
        o = s
        while rd(o, 'I')[0] in (0x10CA330, 0x10D0DAC): o = rd(o + 0x34, 'I')[0]
        cont = call(vfn(o, 4), o); key = call(vfn(cont, 2), cont); theirs = []
        while key != 0xFFFFFFFF and len(theirs) < 5000:
            tri = call(vfn(cont, 5), cont, key, buf)
            if tri: theirs.append(sum((app(c, t, rd(tri + 0x20 + 16 * k, '3f')) for k in range(3)), ()))
            n = call(vfn(cont, 3), cont, key)
            if name == 'terrain':                                  # its key function only knows the two halves of one cell; the rest comes from the tree query
                x, z, h = key >> 1 & 0x7FFF, key >> 16, key & 1
                if h: x += 1; h = 0; (x, z) = (0, z + 1) if x == 8 else (x, z); n = 0xFFFFFFFF if z == 8 else z << 16 | x << 1
                else: n = key | 1
            key = n
        def flipset(L): return [sorted((T[0:3], T[3:6], T[6:9])) for T in L]
        A, M = flipset(theirs), flipset(mine)
        hit = sum(any(all(abs(p - q) < 2e-3 for u, v in zip(a, m) for p, q in zip(u, v)) for m in M) for a in A); ok = hit == len(A) == len(M) and hit > 0
        order = sum(any(all(abs(p - q) < 2e-3 for p, q in zip(a[k:] + a[:k], m)) for m in mine for k in (0, 3, 6)) for a in theirs); extra = f'{hit} of {len(A)} triangles agree, {order} with the same winding'
    else:
        def bounds(q): call(vfn(q, 7), q, tb, 0.0, ab); return rd(ab, '3f'), rd(ab + 16, '3f')
        xb = struct.pack('<16f', *c[0], 0, *c[1], 0, *c[2], 0, *t, 1); uc.mem_write(tb, xb)
        if kind == 'list': bs = [bounds(q) for q in (kids[0], kids[2])]; lo = [min(b[0][k] for b in bs) for k in range(3)]; hi = [max(b[1][k] for b in bs) for k in range(3)]
        else: lo, hi = bounds(s)
        ml = [min(T[k + j] for T in mine for j in (0, 3, 6)) for k in range(3)] if mine else [9e9] * 3; mh = [max(T[k + j] for T in mine for j in (0, 3, 6)) for k in range(3)] if mine else [9e9] * 3
        e = max(max(abs(p - q) for p, q in zip(lo, ml)), max(abs(p - q) for p, q in zip(hi, mh))); ok = e < (0.25 if kind == 'loose' else 0.12 if name in ('box', 'transform', 'convex translate', 'list with a disabled child') else 5e-3); extra = f'bounds differ by {e:.4f}, {len(mine)} triangles'
    fails += not ok; print('ok  ' if ok else 'FAIL', f'{name:28}', extra, r.stderr.strip())
# the bounds the game caches for a mesh (world space, +0x60 / +0x70, for the transform at +0x20): a near mesh must be read, a far one may be skipped, a stale cache must not hide anything
for what in ('near', 'far', 'stale'):
    c, t = X[0]; o = cases[0][1]
    while rd(o, 'I')[0] in (0x10CA330, 0x10D0DAC): o = rd(o + 0x34, 'I')[0]
    xb = struct.pack('<16f', *c[0], 0, *c[1], 0, *c[2], 0, *t, 1); uc.mem_write(BASE, blob); uc.mem_write(tb, xb); call(vfn(o, 7), o, tb, 0.0, ab); box6 = bytes(uc.mem_read(ab, 32)); m2 = bytearray(blob)
    def put(a, b): m2[a - BASE:a - BASE + len(b)] = b
    if what == 'stale': box6 = struct.pack('<8f', *[5000 + i for i in range(3)], 0, *[5010 + i for i in range(3)], 0); xb = struct.pack('<16f', *c[0], 0, *c[1], 0, *c[2], 0, *[q + 3 for q in t], 1)
    assert struct.unpack('<f', box6[:4]) != struct.unpack('<f', box6[16:20])
    put(o + 0x20, xb); put(o + 0x60, box6); put(o + 0x80, struct.pack('<f', rd(o + 0x90, 'f')[0])); open(tmp + '/blob2', 'wb').write(m2)
    if what != 'stale': uc.mem_write(BASE, bytes(m2)); uc.mem_write(tb, xb); call(vfn(o, 7), o, tb, 0.0, ab); assert bytes(uc.mem_read(ab, 12)) == box6[:12]      # the game itself answers from this cache
    q = [p + (40 if what == 'far' else 0) for p in t]; r = subprocess.run([sys.argv[2], tmp + '/blob2', hex(BASE), hex(hkw), '0', hex(isl), repr(K), *map(str, q), '8'], capture_output=True, text=True); n = r.stdout.count('\n')
    ok = (n == 0) if what == 'far' else n >= 25; fails += not ok; print('ok  ' if ok else 'FAIL', f'cached bounds, {what:13}', f'{n} triangles', r.stderr.strip())
print(fails, 'failed'); sys.exit(fails > 0)
