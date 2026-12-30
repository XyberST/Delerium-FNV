// The C door tools/couple_test.py uses.
#include "couple.h"
#include <cstring>
#include "drama.h"
static unsigned g_mask = 0x1FFFFF; static float g_grav = 9.81f;
extern "C" void cb_gravity(float g) { g_grav = g; }            // in the simulation's metres: less than 9.81 for a body bigger than a man
extern "C" void cb_mask(unsigned m) { g_mask = m; }              // which parts have a body of their own (the game's ragdoll has none for the pelvis, the clavicles and one spine part)
static V3 v3(const float* f) { return { f[0], f[1], f[2] }; } static void o3(float* f, V3 v) { f[0] = v.x; f[1] = v.y; f[2] = v.z; }
static_assert(sizeof(CoupleCfg) == 17 * sizeof(float), "tell the cfg lists in tools/*.py");
static Walker g_walk[8]; static int g_walkN = 0;
extern "C" void cb_walkers(const float* f, int n) { g_walkN = n; for (int i = 0; i < n; i++, f += 8) g_walk[i] = { v3(f), v3(f + 3), f[6], f[7] }; }   // living characters: foot, speed, height, radius
extern "C" float cb_stuck(void* b) { float m = 0; for (float x : ((CoupleBody*)b)->stuck) m = m > x ? m : x; return m; }
extern "C" void* cb_new(const int* par, const float* lp, const float* la) { auto* b = new CoupleBody(); for (int i = 0; i < 21; i++) { b->parent[i] = par[i]; b->toParentJoint[i] = v3(lp + i * 3); b->toJoint[i] = v3(la + i * 3); } return b; }
extern "C" float cb_step(void* b, const float* cfg, float* sim, float* real, float dt, float back, int limp, int first, float* worst) {   // 13 floats a part: p, q xyzw, v, w
	CoupleCfg c; if (cfg) memcpy(&c, cfg, sizeof c); CouplePart s[21], r[21]; bool has[21]; CouplePart* P[2] = { s, r }; float* F[2] = { sim, real };
	for (int k = 0; k < 2; k++) for (int i = 0; i < 21; i++) { const float* f = F[k] + i * 13; P[k][i] = { v3(f), v3(f + 7), v3(f + 10), { f[3], f[4], f[5], f[6] } }; has[i] = g_mask >> i & 1; }
	const float m = Couple(c, *(CoupleBody*)b, s, r, has, dt, back, limp != 0, first != 0, { 0, 0, -g_grav }, worst, nullptr);
	if (!first) MakeWay(*(CoupleBody*)b, g_walk, g_walkN, s, r, has, dt, back > 0);
	for (int k = 0; k < 2; k++) for (int i = 0; i < 21; i++) { float* f = F[k] + i * 13; const CouplePart& p = P[k][i]; o3(f, p.p); f[3] = p.q.x; f[4] = p.q.y; f[5] = p.q.z; f[6] = p.q.w; o3(f + 7, p.v); o3(f + 10, p.w); }
	return m;
}
extern "C" int cb_drama(float d, const char** names, float* v, float* push, float* time) { DramaParam p[16]; const int n = DramaParams(d, p); for (int i = 0; i < n; i++) { names[i] = p[i].name; v[i] = p[i].value; } *push = DramaPush(d); *time = DramaTime(d); return n; }
extern "C" int cb_moved(void* b) { return ((CoupleBody*)b)->moved; }
extern "C" void cb_weaken(void* b, float s) { ((CoupleBody*)b)->strength = s; }      // as if it had just been knocked
extern "C" float cb_strength(void* b) { return ((CoupleBody*)b)->strength; }
extern "C" float cb_helped(void* b) { return ((CoupleBody*)b)->helped; }
extern "C" void cb_alone(float* sim, float dt, float clutch, float side) {      // PainAlone, for the old drive
	CouplePart s[21]; for (int i = 0; i < 21; i++) { const float* f = sim + i * 13; s[i] = { v3(f), v3(f + 7), v3(f + 10), { f[3], f[4], f[5], f[6] } }; }
	PainAlone(s, dt, clutch, side);
	for (int i = 0; i < 21; i++) { o3(sim + i * 13 + 7, s[i].v); o3(sim + i * 13 + 10, s[i].w); }
}

#include "frames.h"
extern "C" int cb_trunk(const float* j, float* q) { V3 at[21]; for (int i = 0; i < 21; i++) at[i] = { j[i * 3], j[i * 3 + 1], j[i * 3 + 2] }; Q o[5]; if (!TrunkFrames(at, o)) return 0; for (int k = 0; k < 5; k++) { q[k * 4] = o[k].x; q[k * 4 + 1] = o[k].y; q[k * 4 + 2] = o[k].z; q[k * 4 + 3] = o[k].w; } return 1; }
