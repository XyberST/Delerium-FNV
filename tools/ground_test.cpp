// Offline test: the ground mesh and ground following against the real engine (native Linux build of the engine). Not part of the plugin.
// g++ -std=c++17 -O1 -D__cdecl= -Isrc tools/ground_test.cpp src/ground.cpp -ldl -o ground_test && ./ground_test <libdelirium_physics.so> data
// Every scene is a height function (plus optional things overhead). A standing body is thrown along +x; it has to end up on the real ground.
#include "engine.h"
#include "ground.h"
#include <dlfcn.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <sstream>
#include <vector>
static EngineApi A;
static int g_failed = 0;
typedef std::function<float(float, float)> Height;
struct Scene { Height ground, over; };                         // over: the top of something overhead (below 'ground' = nothing there)
static int Ray(void* c, float x, float y, float top, float bottom, float& z) {
	auto* s = (Scene*)c; if (s->over) { const float o = s->over(x, y); if (o <= top && o >= bottom) { z = o; return 1; } }
	const float g = s->ground(x, y); if (g > top || g < bottom) return 0; z = g; return 1;
}
static NmBuild* Fit(const char* dir) {
	std::string d = dir, js; { std::ifstream f(d + "/skyrim_character.json"); std::stringstream ss; ss << f.rdbuf(); js = ss.str(); }
	if (A.nm_init_character_file((d + "/skyrim_character.json").c_str()) < 0) return nullptr;
	NmBuild* base = A.nm_build_from_character(js.c_str()); std::vector<float> j; { std::ifstream f(d + "/fnv_joints.txt"); float v; while (f >> v) j.push_back(v); }
	std::vector<float> r(84); for (int i = 0; i < 21; i++) { float p[3], q[4]; A.nm_build_part_frame(base, i, p, q); memcpy(&r[i * 4], q, 16); }
	return A.nm_build_remap(base, j.data(), r.data(), 0x1FFFFF);
}
static NmWorld* Build(const GroundGrid& g, bool trusted, GroundResult& r) {
	std::vector<float> pos; std::vector<uint32_t> tri; r = GroundMesh(g, trusted, pos, tri); if (!r.use) return nullptr;
	NmWorld* w = A.nm_world_create(); if (!tri.empty()) A.nm_world_add_mesh(w, pos.data(), (int)pos.size() / 3, tri.data(), (int)tri.size() / 3, nullptr);
	A.nm_world_add_floor(w, g.cx, g.cy, r.floorZ, 12.0f); return w;
}
// The same decisions as Step() and FinishGround() in observe.cpp.
static void Run(NmBuild* fit, const char* name, Scene sc, float vx, float vz, float seconds = 10, int fps = 60) {
	GroundGrid g; GroundInit(g, 0, 0, 0.35f, 10); while (!g.done()) GroundWork(g, 120, Ray, &sc);
	GroundResult r; NmWorld* w = Build(g, true, r); if (!w) { printf("FAIL %-30s no first mesh\n", name); g_failed++; return; }
	const float zero[3] = { 0, 0, 0 }, dt = 1.0f / fps; NmAgent* a = A.nm_agent_create(fit, zero, 0, 0.3f); float tr[147], st[273]; A.nm_agent_get_part_transforms(a, tr, 21);
	for (int i = 0; i < 21; i++) { float* o = st + i * 13; memcpy(o, tr + i * 7, 28); o[7] = vx; o[8] = 0; o[9] = vz; o[10] = o[11] = o[12] = 0; }
	A.nm_agent_set_mode(a, 0); A.nm_agent_set_part_states(a, st, 21); const float at[3] = { 0, 0, 1.3f }, d[3] = { 1, 0, 0 }; A.nm_agent_task_shot(a, w, nullptr, 10, at, d, 1.0f);
	GroundGrid* n = nullptr; float gcx = 0, gcy = 0, gLow = r.low, gFrom = tr[2], gLast = -9, rt = 0, hang = 0, hangMax = 0, below = 0; bool gOpen = r.open; int refreshed = 0, refused = 0;
	for (int f = 0; f < seconds * fps; f++) {
		A.nm_agent_step(a, w, dt); rt += dt; A.nm_agent_get_part_transforms(a, tr, 21); float com[3], cv[3] = { 0, 0, 0 }; A.nm_agent_get_com(a, com, cv);
		const float over = tr[2] - sc.ground(tr[0], tr[1]);
		if (over > 1.3f && std::fabs(cv[2]) < 0.5f && sc.ground(tr[0] - 0.6f, tr[1]) < tr[2] - 1.3f && rt > 0.6f) { hang += dt; hangMax = std::max(hangMax, hang); } else hang = 0;   // clear of the ledge, high up and not falling
		below = std::min(below, over);
		if (n) {
			GroundWork(*n, 100, Ray, &sc);
			if (n->done()) { GroundResult q; if (NmWorld* w2 = Build(*n, true, q)) { A.nm_world_destroy(w); w = w2; gcx = n->cx; gcy = n->cy; gLow = q.low; gOpen = q.open; refreshed++; } else { gLast = rt + 0.4f; refused++; } delete n; n = nullptr; }
		} else if (f % 4 == 0 && rt - gLast > 0.25f) {
			const float reach = 3.5f, ex0 = cv[0] * 0.4f, ey0 = cv[1] * 0.4f;
			if (std::hypot(tr[0] + ex0 - gcx, tr[1] + ey0 - gcy) > reach * 0.45f || tr[2] < gLow - 0.1f || (gOpen && tr[2] < gFrom - 2.0f)) {
				const float el = std::hypot(ex0, ey0), k = el > reach * 0.6f ? reach * 0.6f / el : 1.0f;
				n = new GroundGrid(); GroundInitFollow(*n, tr[0] + ex0 * k, tr[1] + ey0 * k, 0.35f, 10, tr[2], -cv[2]); gFrom = tr[2]; gLast = rt;
			}
		}
	}
	const float off = tr[2] - sc.ground(tr[0], tr[1]); const bool ok = off > -0.1f && off < 0.6f && hangMax < 0.2f;
	printf("%s %-30s rest x %.2f, pelvis z %.2f, %.2f m above the ground; hung %.2f s; lowest %.2f; %d refreshes, %d refused\n", ok ? "ok  " : "FAIL", name, tr[0], tr[2], off, hangMax, below, refreshed, refused);
	if (!ok) g_failed++;
	delete n; A.nm_agent_destroy(a); A.nm_world_destroy(w);
}
static void Check(bool ok, const char* what) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); if (!ok) g_failed++; }
static float At(const GroundGrid& g, float x, float y, uint8_t& state) { const int i = (int)std::lround((x - g.cx) / g.cell) + g.half, j = (int)std::lround((y - g.cy) / g.cell) + g.half; state = g.ok[j * g.side() + i]; return g.h[j * g.side() + i]; }
int main(int argc, char** argv) {
	void* h = argc > 2 ? dlopen(argv[1], RTLD_NOW) : nullptr; if (!h) { puts("usage: ground_test <engine .so> <data dir>"); return 1; }
#define NM_FN(ret, name, args) *(void**)&A.name = dlsym(h, #name);
#include "engine_api.inc"
#undef NM_FN
	NmBuild* fit = Fit(argv[2]); if (!fit) { puts("fit failed"); return 1; }
	Height flat = [](float, float) { return 0.0f; };
	auto ledge = [](float drop) { return [=](float x, float) { return x < 0.8f ? 0.0f : -drop; }; };
	Height stairs = [](float x, float) { return x < 0.5f ? 0.0f : -0.2f * std::floor((std::min(x, 8.0f) - 0.5f) / 0.28f + 1); };
	Height up = [](float x, float) { return x < 0.5f ? 0.0f : 0.2f * std::floor((std::min(x, 5.0f) - 0.5f) / 0.28f + 1); };
	{ uint8_t st; float z;                                                                    // geometry only
	  Scene s{ up, nullptr }; GroundGrid g; GroundInitFollow(g, 2.0f, 0, 0.35f, 10, up(2.0f, 0) + 0.15f, 0); while (!g.done()) GroundWork(g, 100, Ray, &s);
	  z = At(g, 3.05f, 0, st); Check(st == kCellGround && std::fabs(z - up(3.05f, 0)) < 0.01f, "stairs going up from a lying body are found");
	  Scene t{ flat, [](float x, float y) { return std::fabs(x - 1.0f) < 0.6f && std::fabs(y) < 0.6f ? 1.0f : -99.0f; } }; GroundInitFollow(g, 0, 0, 0.35f, 10, 0.15f, 0); while (!g.done()) GroundWork(g, 100, Ray, &t);
	  z = At(g, 1.05f, 0, st); Check(st == kCellGround && z == 0.0f, "a table top overhead is not ground, the floor beneath it is");
	  Scene gap{ [](float x, float y) { return std::fabs(x - 0.7f) < 0.1f && std::fabs(y) < 0.1f ? -50.0f : 0.0f; }, nullptr }; GroundInit(g, 0, 0, 0.35f, 10); while (!g.done()) GroundWork(g, 100, Ray, &gap);
	  std::vector<float> p; std::vector<uint32_t> tr; GroundResult r = GroundMesh(g, true, p, tr); Check(r.use && !r.open && r.low == 0.0f, "a one-cell seam in a floor is closed");
	  Scene none{ [](float, float) { return -500.0f; }, nullptr }; GroundInit(g, 0, 0, 0.35f, 10); while (!g.done()) GroundWork(g, 100, Ray, &none);
	  Check(!GroundMesh(g, false, p, tr).use, "no hits at all from an unproven layer is not believed"); }
	for (float v : { 1.5f, 3.0f, 6.0f }) {
		printf("-- thrown at %.1f m/s\n", v);
		Run(fit, "flat floor", { flat, nullptr }, v, 1); Run(fit, "drop 1 m", { ledge(1), nullptr }, v, 1); Run(fit, "drop 3 m", { ledge(3), nullptr }, v, 1); Run(fit, "drop 6 m", { ledge(6), nullptr }, v, 1);
		Run(fit, "drop 12 m", { ledge(12), nullptr }, v, 1); Run(fit, "drop 25 m", { ledge(25), nullptr }, v, 1); Run(fit, "drop 60 m", { ledge(60), nullptr }, v, 1); Run(fit, "drop 25 m, 30 fps", { ledge(25), nullptr }, v, 1, 10, 30);
		Run(fit, "stairs down", { stairs, nullptr }, v, 1); Run(fit, "stairs up", { up, nullptr }, v, 1);
		Run(fit, "bed in the way", { [](float x, float y) { return x > 0.5f && x < 2.0f && std::fabs(y) < 0.6f ? 0.55f : 0.0f; }, nullptr }, v, 1);
	}
	printf("%d failed\n", g_failed); return g_failed ? 1 : 0;
}
