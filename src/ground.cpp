#include "ground.h"
#include <algorithm>
#include <cmath>

static const float kClimb = 0.5f;       // highest step between neighbouring cells that still counts as one walkable surface (m)
static const float kSeam = 1.0f;        // a single cell this much below nearly all its neighbours is a gap between two floor pieces, not a pit (m)

static void Reset(GroundGrid& g, float cx, float cy, float cell, int half) {
	g.cx = cx; g.cy = cy; g.cell = cell; g.half = std::max(1, std::min(half, 24));
	g.h.assign(g.total(), 0.0f); g.ok.assign(g.total(), kCellUnknown); g.next = 0; g.redo.clear(); g.redone = 0; g.linked = false;
}
void GroundInit(GroundGrid& g, float cx, float cy, float cell, int half) {
	Reset(g, cx, cy, cell, half); g.zMin = -7.0f; g.zFree = 0.9f; g.zMax = 1.35f; g.zTop = 1.4f;
}
void GroundInitFollow(GroundGrid& g, float cx, float cy, float cell, int half, float bodyZ, float fallSpeed) {
	Reset(g, cx, cy, cell, half);
	g.zMin = bodyZ - std::max(7.0f, std::min(fallSpeed, 20.0f)); g.zFree = bodyZ + 0.4f; g.zMax = bodyZ + 1.35f; g.zTop = bodyZ + 1.4f;
}
template <class F> static void Around(int n, int c, F f) {
	const int i = c % n, j = c / n;
	for (int dj = -1; dj <= 1; dj++) for (int di = -1; di <= 1; di++) {
		const int ii = i + di, jj = j + dj;
		if ((di || dj) && ii >= 0 && jj >= 0 && ii < n && jj < n) f(jj * n + ii);
	}
}
static void Sample(GroundGrid& g, int c, float top, GroundRay ray, void* ctx) {
	const int n = g.side(); float z = 0;
	const int r = ray(ctx, g.cx + (c % n - g.half) * g.cell, g.cy + (c / n - g.half) * g.cell, top, g.zMin, z);
	g.ok[c] = r < 0 ? kCellUnknown : r == 0 ? kCellOpen : z <= g.zMax ? kCellGround : kCellUnknown;
	g.h[c] = g.ok[c] == kCellGround ? z : 0.0f;
	if (r > 0 && g.ok[c] == kCellUnknown) g.redo.push_back(c);
}
// Ground higher than zFree counts only when a chain of small steps leads up to it from ground that is accepted outright.
static void Link(GroundGrid& g) {
	const int n = g.side(); std::vector<uint8_t> in(g.total(), 0); std::vector<int> todo;
	for (int c = 0; c < g.total(); c++) if (g.ok[c] == kCellGround && g.h[c] <= g.zFree) { in[c] = 1; todo.push_back(c); }
	while (!todo.empty()) {
		const int c = todo.back(); todo.pop_back();
		Around(n, c, [&](int o) { if (!in[o] && g.ok[o] == kCellGround && std::fabs(g.h[o] - g.h[c]) <= kClimb) { in[o] = 1; todo.push_back(o); } });
	}
	for (int c = 0; c < g.total(); c++) if (g.ok[c] == kCellGround && !in[c]) { g.ok[c] = kCellUnknown; g.redo.push_back(c); }
	g.linked = true;
}
void GroundWork(GroundGrid& g, int maxSamples, GroundRay ray, void* ctx) {
	for (; maxSamples > 0 && g.next < g.total(); maxSamples--) Sample(g, g.next++, g.zTop, ray, ctx);
	if (g.next < g.total()) return;
	if (!g.linked) Link(g);
	for (; maxSamples > 0 && g.redone < g.redo.size(); maxSamples--) {
		const int c = g.redo[g.redone++]; const int n = g.side(); float z = 0;
		const int r = ray(ctx, g.cx + (c % n - g.half) * g.cell, g.cy + (c / n - g.half) * g.cell, g.zFree, g.zMin, z);
		if (r > 0) { g.ok[c] = kCellGround; g.h[c] = z; }                        // nothing hit from here says little: the ray may have started inside a solid
	}
}
GroundResult GroundMesh(const GroundGrid& g, bool trusted, std::vector<float>& pos, std::vector<uint32_t>& tri) {
	GroundResult res; pos.clear(); tri.clear();
	const int n = g.side(), ground = g.count(kCellGround), open = g.count(kCellOpen);
	const bool mostly = ground >= g.total() * 2 / 5;
	res.use = mostly || (trusted && ground + open >= g.total() * 2 / 5);
	if (!res.use) return res;
	std::vector<float> h = g.h; std::vector<uint8_t> ok = g.ok;
	for (int c = 0; c < g.total(); c++) {                                       // seams: one cell open or far lower in the middle of a floor
		if (g.ok[c] == kCellUnknown) continue;
		float s = 0; int above = 0;
		Around(n, c, [&](int o) { if (g.ok[o] == kCellGround && (g.ok[c] == kCellOpen || g.h[o] > g.h[c] + kSeam)) { s += g.h[o]; above++; } });
		if (above >= 6) { h[c] = s / above; ok[c] = kCellGround; }
	}
	for (int pass = 0; pass < 6; pass++) {                                     // unknown cells take the average of the ground around them; open ones stay open
		std::vector<float> nh = h; std::vector<uint8_t> nok = ok; bool any = false;
		for (int c = 0; c < g.total(); c++) {
			if (ok[c] != kCellUnknown) continue;
			float s = 0; int k = 0; Around(n, c, [&](int o) { if (ok[o] == kCellGround) { s += h[o]; k++; } });
			if (k) { nh[c] = s / k; nok[c] = kCellGround; any = true; }
		}
		h.swap(nh); ok.swap(nok); if (!any) break;
	}
	res.low = 1e9f; pos.reserve(n * n * 3);
	for (int c = 0; c < g.total(); c++) {
		const bool solid = ok[c] == kCellGround;
		if (solid) res.low = std::min(res.low, h[c]);
		if (ok[c] == kCellOpen) res.open = true;
		pos.push_back(g.cx + (c % n - g.half) * g.cell); pos.push_back(g.cy + (c / n - g.half) * g.cell); pos.push_back(solid ? h[c] : g.zMin);
	}
	if (res.low > 1e8f) res.low = g.zMin;
	auto T = [&](uint32_t a, uint32_t b, uint32_t c) { if (ok[a] == kCellGround && ok[b] == kCellGround && ok[c] == kCellGround) { tri.push_back(a); tri.push_back(b); tri.push_back(c); } };
	for (int j = 0; j + 1 < n; j++) for (int i = 0; i + 1 < n; i++) {         // counter-clockwise seen from above: the normal points up
		const uint32_t a = j * n + i, b = a + 1, c = a + n, d = c + 1; T(a, b, d); T(a, d, c);
	}
	res.floorZ = (res.open ? g.zMin : res.low) - 1.2f;                          // under an open drop: below everything the rays looked at
	return res;
}
