// The collision world of a ragdoll put together in slices (src/statics.cpp), against doing it in one go: same triangles, same behaviour, how long each frame takes.
// g++ -std=c++17 -O2 -Isrc tools/world_test.cpp src/statics.cpp -ldl -o world_test && ./world_test <libdelirium_physics.so> data
#include "actor.h"
#include "statics.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <dlfcn.h>
#include <fstream>
#include <sstream>
struct NmWorld; struct NmAgent; struct NmBuild;
static const uint32_t B = 0x100000; static std::vector<uint8_t> M(B);
bool Rd(uint32_t a, void* o, size_t n) { if (a < B || (uint64_t)a + n > (uint64_t)B + M.size()) return false; memcpy(o, &M[a - B], n); return true; }
static uint32_t New(size_t n) { const uint32_t a = B + (uint32_t)M.size(); M.resize(M.size() + (n + 15) / 16 * 16); return a; }
template <class T> void W(uint32_t a, T v) { memcpy(&M[a - B], &v, sizeof v); }
static uint32_t Body(uint32_t shape, float x, float y, float z) { const uint32_t b = New(0x130); W(b + 0x10, shape); W(b + 0x2C, 1u); for (int i = 0; i < 3; i++) W(b + 0xF0 + i * 20, 1.0f); W(b + 0x120, x); W(b + 0x124, y); W(b + 0x128, z); return b; }
static double Now() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
int main(int c, char** v) {
	if (c < 3) return 2; void* L = dlopen(v[1], RTLD_NOW); if (!L) { puts(dlerror()); return 2; } const std::string D = std::string(v[2]) + "/"; int bad = 0;
#define F(r, n, a) auto n = (r(*) a)dlsym(L, #n);
	F(int, nm_init_character_file, (const char*)) F(NmBuild*, nm_build_from_character, (const char*)) F(int, nm_build_part_frame, (NmBuild*, int, float*, float*)) F(NmBuild*, nm_build_remap, (NmBuild*, const float*, const float*, uint32_t))
	F(NmWorld*, nm_world_create, ()) F(void, nm_world_destroy, (NmWorld*)) F(int, nm_world_add_mesh, (NmWorld*, const float*, int, const uint32_t*, int, const uint8_t*)) F(int, nm_world_set_mesh, (NmWorld*, uint64_t, const float*, int, const uint32_t*, int, const uint8_t*)) F(int, nm_world_add_floor, (NmWorld*, float, float, float, float))
	F(NmAgent*, nm_agent_create, (NmBuild*, const float*, float, float)) F(void, nm_agent_destroy, (NmAgent*)) F(int, nm_agent_get_part_transforms, (NmAgent*, float*, int)) F(int, nm_agent_set_part_states, (NmAgent*, const float*, int)) F(int, nm_agent_task_shot, (NmAgent*, NmWorld*, const char*, int, const float*, const float*, float)) F(int, nm_agent_step, (NmAgent*, NmWorld*, float)) F(int, nm_agent_get_com, (NmAgent*, float*, float*))
	// the game's memory: a bumpy floor mesh in pieces and boxes on it (Havok units; 1 = 0.1 m)
	const uint32_t hk = New(0x60), isl = New(0x60); W(hk, 0x10C3BC4u); W(hk + 0x20, isl); W(isl, 0x10CCF28u); std::vector<uint32_t> bodies; const int N = 16;
	for (int py = -3; py < 3; py++) for (int px = -3; px < 3; px++) {
		const uint32_t s = New(0xA0), d = New(0x20), pv = New((N + 1) * (N + 1) * 12), pt = New(N * N * 16); W(s, 0x10C755Cu); W(s + 0x84, d); for (int k = 0; k < 3; k++) W(s + 0x90 + k * 4, 1.0f); W(d + 8, (uint32_t)(N * N * 2)); W(d + 0xC, (uint32_t)((N + 1) * (N + 1))); W(d + 0x14, pt); W(d + 0x18, pv);
		for (int j = 0; j <= N; j++) for (int i = 0; i <= N; i++) { const float x = (px + i / (float)N) * 20, y = (py + j / (float)N) * 20; W(pv + (j * (N + 1) + i) * 12, x); W(pv + (j * (N + 1) + i) * 12 + 4, y); W(pv + (j * (N + 1) + i) * 12 + 8, 0.15f * std::sin(x * .4f) * std::cos(y * .3f)); }
		for (int j = 0; j < N; j++) for (int i = 0; i < N; i++) { const uint16_t a = j * (N + 1) + i, t[8] = { a, (uint16_t)(a + 1), (uint16_t)(a + N + 2), 0, a, (uint16_t)(a + N + 2), (uint16_t)(a + N + 1), 0 }; W(pt + (j * N + i) * 16, *(const std::array<uint16_t, 8>*)t); }
		bodies.push_back(Body(s, 0, 0, 0));
	}
	const uint32_t box = New(0x30); W(box, 0x10C70B4u); W(box + 0x20, 2.0f); W(box + 0x24, 2.0f); W(box + 0x28, 3.0f); for (int i = 0; i < 400; i++) { const float a = i * 2.4f, r = 26 + (i % 40) * 4.0f; bodies.push_back(Body(box, r * std::cos(a), r * std::sin(a), 3)); }
	const uint32_t arr = New(bodies.size() * 4); for (size_t i = 0; i < bodies.size(); i++) W(arr + (uint32_t)i * 4, bodies[i]); W(isl + 0x48, arr); W(isl + 0x4C, (uint32_t)bodies.size());
	const WorldXform root{ { 1, 0, 0, 0, 1, 0, 0, 0, 1 }, { 0, 0, 0 }, 1 }; const float U = 0.0142875f, at[3] = { 0, 0, 1 };
	StaticTris all; StaticStats st; GatherStatics(hk, root, U, at, 5, 3, 8, 20000, all, st);
	StaticsJob j; j.root = root; j.unitToMetres = U; j.centre[2] = 1; int slices = 1; if (!StaticsBegin(j, hk)) return 1; while (!StaticsWork(j, 0.0)) slices++;
	bool same = j.out.pos == all.pos && j.out.tri == all.tri; printf("%s sliced read: %d slices, %zu triangles (%zu in one go), %d unreadable\n", same ? "ok  " : "FAIL", slices, j.out.count(), all.count(), j.st.bad); bad += !same;
	{ StaticsJob k; k.root = root; k.unitToMetres = U; k.centre[2] = 1; StaticsBegin(k, hk); StaticsWork(k, 0.0); const uint32_t keep = bodies[5] + 0x10; uint32_t old; Rd(keep, &old, 4); W(keep, 0xDEADBEE0u); while (!StaticsWork(k, 0.0)) {} W(keep, old); const bool ok = k.st.bad == 1; printf("%s a body freed between slices is passed over\n", ok ? "ok  " : "FAIL"); bad += !ok; }
	auto tiles = StaticsTiles(all, at, 5); auto Key = [](const float* p) { std::array<float, 9> a; memcpy(a.data(), p, 36); return a; }; std::vector<std::array<float, 9>> x, y; bool near_ = true; float last = 0; size_t most = 0;
	for (size_t i = 0; i < all.tri.size(); i += 3) { float p[9]; for (int k = 0; k < 3; k++) memcpy(p + k * 3, &all.pos[all.tri[i + k] * 3], 12); x.push_back(Key(p)); }
	for (auto& t : tiles) { near_ = near_ && t.dist >= last; last = t.dist; most = std::max(most, t.pos.size() / 9); for (size_t i = 0; i < t.pos.size(); i += 9) y.push_back(Key(&t.pos[i])); }
	std::sort(x.begin(), x.end()); std::sort(y.begin(), y.end()); same = x == y && near_; printf("%s tiles: %zu, the biggest %zu triangles, none lost, nearest first\n", same ? "ok  " : "FAIL", tiles.size(), most); bad += !same;
	auto Floor = [&](NmWorld* w, float z, float half) { const int n = (int)std::ceil(half / 4); const float q = half / n; std::vector<float> p; std::vector<uint32_t> t; for (int i = -n; i < n; i++) for (int k = -n; k < n; k++) { const uint32_t o = p.size() / 3; const float a = i * q, b = k * q; for (float f : { a, b, z, a + q, b, z, a + q, b + q, z, a, b + q, z }) p.push_back(f); for (uint32_t f : { 0, 1, 2, 0, 2, 3 }) t.push_back(o + f); } return nm_world_set_mesh(w, 1, p.data(), p.size() / 3, t.data(), t.size() / 3, nullptr); };
	auto Whole = [&] { NmWorld* w = nm_world_create(); nm_world_add_mesh(w, all.pos.data(), all.pos.size() / 3, all.tri.data(), all.count(), nullptr); nm_world_add_floor(w, 0, 0, -8.2f, 12); return w; };
	std::vector<double> cost; auto Tiled = [&] { NmWorld* w = nm_world_create(); cost.clear(); double t0 = Now(); Floor(w, -8.2f, 12); cost.push_back(Now() - t0); for (size_t i = 0; i < tiles.size(); i++) { t0 = Now(); const size_t n = tiles[i].pos.size() / 3; std::vector<uint32_t> ix(n); for (size_t k = 0; k < n; k++) ix[k] = k; if (nm_world_set_mesh(w, 2 + i, tiles[i].pos.data(), n, ix.data(), n / 3, nullptr)) bad++; cost.push_back(Now() - t0); } return w; };
	double t0 = Now(); NmWorld* w1 = Whole(); const double whole = Now() - t0; NmWorld* w2 = Tiled(); double sum = 0, top = 0; for (double q : cost) { sum += q; top = std::max(top, q); }
	printf("     one go %.1f ms in one frame; tiled %.1f ms in all, the longest piece %.2f ms\n", whole, sum, top);
	// the same falls on both, and on a flat floor of 1 m squares / 4 m squares
	nm_init_character_file((D + "skyrim_character.json").c_str()); std::stringstream js; js << std::ifstream(D + "skyrim_character.json").rdbuf(); NmBuild* base = nm_build_from_character(js.str().c_str()); std::vector<float> jo, ro(84); { std::ifstream f(D + "fnv_joints.txt"); float q; while (f >> q) jo.push_back(q); }
	for (int i = 0; i < 21; i++) { float p[3]; nm_build_part_frame(base, i, p, &ro[i * 4]); } NmBuild* fit = nm_build_remap(base, jo.data(), ro.data(), 0x1FFFFF);
	NmWorld *f1 = nm_world_create(), *f2 = nm_world_create(); nm_world_add_floor(f1, 0, 0, 0, 20); Floor(f2, 0, 20);
	NmWorld* ws[4] = { w1, w2, f1, f2 }; const char* nm[4] = { "one mesh", "tiles", "floor 1 m", "floor 4 m" }; float res[4][3];
	for (int k = 0; k < 4; k++) { float h = 0, far_ = 0, fast = 0; const int R = 24;
		for (int r = 0; r < R; r++) {
			const float o[3] = { 0, 0, 0.03f }, an = r * 0.7f, dir[3] = { std::cos(an), std::sin(an), 0 }; NmAgent* a = nm_agent_create(fit, o, an, 0.3f); float t[147], s[273]; nm_agent_get_part_transforms(a, t, 21);
			for (int i = 0; i < 21; i++) { memcpy(s + i * 13, t + i * 7, 28); const float g = 2.0f + r % 4; const float vel[6] = { dir[0] * g, dir[1] * g, 0.5f, 0, 0, 0 }; memcpy(s + i * 13 + 7, vel, 24); } nm_agent_set_part_states(a, s, 21);
			nm_agent_task_shot(a, ws[k], nullptr, 10, t + 70, dir, 1.0f); float com[3], cv[3]; for (int i = 0; i < 240; i++) nm_agent_step(a, ws[k], 1 / 60.0f); nm_agent_get_com(a, com, cv);
			h += com[2] / R; far_ += std::hypot(com[0], com[1]) / R; fast = std::max(fast, std::sqrt(cv[0] * cv[0] + cv[1] * cv[1] + cv[2] * cv[2])); if (com[2] < -0.1f) { printf("FAIL %s: fell through (%.2f)\n", nm[k], com[2]); bad++; } nm_agent_destroy(a);
		}
		res[k][0] = h; res[k][1] = far_; res[k][2] = fast; printf("     %-10s after 4 s: centre %.3f m high, %.2f m away, fastest %.2f m/s\n", nm[k], h, far_, fast); }
	for (int k = 0; k < 4; k += 2) { const bool ok = std::fabs(res[k][0] - res[k + 1][0]) < 0.03f && std::fabs(res[k][1] - res[k + 1][1]) < 0.35f; printf("%s %s and %s behave alike\n", ok ? "ok  " : "FAIL", nm[k], nm[k + 1]); bad += !ok; }
	printf("%d failed\n", bad); return bad != 0;
}
