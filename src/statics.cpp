#include "statics.h"
#include "actor.h"
#include "mathx.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>

namespace {
// vtables of the Havok shapes (FalloutNV.exe 1.4.0.525)
enum : uint32_t { kPacked = 0x10C755C, kStrips = 0x10C75C4, kMopp = 0x10D0DAC, kScaledMopp = 0x10CA330, kList = 0x10CC3D8, kXform = 0x10CC41C, kConvexXform = 0x10D102C, kConvexMove = 0x10D0E5C,
	kBox = 0x10C70B4, kSphere = 0x10CB5AC, kCapsule = 0x10CE25C, kHull = 0x10D0FC4, kFieldTree = 0x10CE404, kFieldTris = 0x10CE390, kField = 0x10C853C };
const uint32_t kStripScale = 0x12682C8;                          // float: what the game multiplies NiTriStrips vertices by
const float kUnitsPerHavok = 7.0f;
bool U32(uint32_t a, uint32_t& v) { return Rd(a, &v, 4); }
bool Vec(uint32_t a, V3& v) { return Rd(a, &v, 12) && std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
V3 Min(V3 a, V3 b) { return { std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z) }; }
V3 Max(V3 a, V3 b) { return { std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z) }; }
V3 Mul(V3 a, V3 b) { return { a.x * b.x, a.y * b.y, a.z * b.z }; }
struct Xf { V3 c[3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } }, t{ 0, 0, 0 };      // Havok's transform: three columns and a translation
	V3 operator()(V3 v) const { return c[0] * v.x + c[1] * v.y + c[2] * v.z + t; }
	V3 back(V3 v) const { const V3 d = v - t; return { dot(c[0], d), dot(c[1], d), dot(c[2], d) }; } };
bool ReadXf(uint32_t a, Xf& x) {
	if (!Vec(a, x.c[0]) || !Vec(a + 16, x.c[1]) || !Vec(a + 32, x.c[2]) || !Vec(a + 48, x.t)) return false;
	for (const V3& c : x.c) { const float l = dot(c, c); if (!(l > 0.9f && l < 1.1f)) return false; }
	return std::fabs(x.t.x) < 1e6f && std::fabs(x.t.y) < 1e6f && std::fabs(x.t.z) < 1e6f;
}
Xf Then(const Xf& a, const Xf& b) { Xf x; for (int i = 0; i < 3; i++) x.c[i] = a.c[0] * b.c[i].x + a.c[1] * b.c[i].y + a.c[2] * b.c[i].z; x.t = a(b.t); return x; }   // b first, then a

bool Same(const Xf& a, const Xf& b) { for (int i = 0; i < 3; i++) if (len(a.c[i] - b.c[i]) > 1e-3f) return false; return len(a.t - b.t) < 1e-2f; }

struct Walker {
	StaticTris& out; StaticStats& st; size_t maxTris;
	const float* R; V3 T; float toM;                             // root frame: Havok units -> metres in it
	V3 qlo, qhi;                                                 // the box, metres in the root frame
	V3 wlo{ 1e30f, 1e30f, 1e30f }, whi{ -1e30f, -1e30f, -1e30f };   // its bounds in the Havok world
	std::vector<V3> vert, vm; std::vector<uint16_t> idx;

	V3 toRoot(V3 w) const { return mulMTV(R, w - T) * toM; }
	void Tri(V3 a, V3 b, V3 c) {                                  // corners in metres, root frame
		const V3 lo = Min(a, Min(b, c)), hi = Max(a, Max(b, c));
		if (lo.x > qhi.x || lo.y > qhi.y || lo.z > qhi.z || hi.x < qlo.x || hi.y < qlo.y || hi.z < qlo.z) return;
		const V3 n = cross(b - a, c - a); if (!(dot(n, n) > 1e-12f)) return;
		if (out.count() >= maxTris) { st.capped++; return; }
		const uint32_t base = (uint32_t)(out.pos.size() / 3);
		for (const V3& v : { a, b, c }) { out.pos.push_back(v.x); out.pos.push_back(v.y); out.pos.push_back(v.z); }
		out.tri.push_back(base); out.tri.push_back(base + 1); out.tri.push_back(base + 2);
	}
	void TriOut(V3 a, V3 b, V3 c, V3 inside) { if (dot(cross(b - a, c - a), (a + b + c) * (1.0f / 3) - inside) < 0) std::swap(b, c); Tri(a, b, c); }
	void Box(const Xf& x, V3 c, V3 h) {
		V3 v[8]; for (int i = 0; i < 8; i++) v[i] = toRoot(x({ c.x + (i & 1 ? h.x : -h.x), c.y + (i & 2 ? h.y : -h.y), c.z + (i & 4 ? h.z : -h.z) }));
		static const int f[6][4] = { { 0, 2, 6, 4 }, { 1, 3, 7, 5 }, { 0, 1, 5, 4 }, { 2, 3, 7, 6 }, { 0, 1, 3, 2 }, { 4, 5, 7, 6 } };
		const V3 mid = toRoot(x(c)); for (auto& q : f) { TriOut(v[q[0]], v[q[1]], v[q[2]], mid); TriOut(v[q[0]], v[q[2]], v[q[3]], mid); }
		st.boxes++;
	}
	void QueryIn(const Xf& x, V3& lo, V3& hi) const {             // the query box in a shape's own frame
		lo = { 1e30f, 1e30f, 1e30f }; hi = { -1e30f, -1e30f, -1e30f };
		for (int i = 0; i < 8; i++) { const V3 p = x.back({ i & 1 ? whi.x : wlo.x, i & 2 ? whi.y : wlo.y, i & 4 ? whi.z : wlo.z }); lo = Min(lo, p); hi = Max(hi, p); }
	}
	static bool Apart(V3 alo, V3 ahi, V3 blo, V3 bhi) { return alo.x > bhi.x || alo.y > bhi.y || alo.z > bhi.z || ahi.x < blo.x || ahi.y < blo.y || ahi.z < blo.z; }
	bool Packed(uint32_t s, const Xf& x) {                        // hkPackedNiTriStripsShape: buildings and most statics
		uint32_t data = 0, nt = 0, nv = 0, pt = 0, pv = 0; V3 sc, lo, hi, blo, bhi; float cached = 0;
		if (!U32(s + 0x84, data) || !Vec(s + 0x90, sc) || !U32(data + 8, nt) || !U32(data + 0xC, nv) || !U32(data + 0x14, pt) || !U32(data + 0x18, pv)) return false;
		if (!nt || !nv) return true;
		if (nt > 400000 || nv > 65536) return false;
		QueryIn(x, lo, hi);
		// The bounds the game keeps for it (+0x60 / +0x70) are in the world, for the transform at +0x20, and only good while that is still the body's transform (see 0xCA37E0).
		Xf cx; if (Rd(s + 0x80, &cached, 4) && cached == sc.x && Vec(s + 0x60, blo) && Vec(s + 0x70, bhi) && blo.x < bhi.x && ReadXf(s + 0x20, cx) && Same(cx, x) && Apart(blo, bhi, wlo - V3{ 0.2f, 0.2f, 0.2f }, whi + V3{ 0.2f, 0.2f, 0.2f })) { st.far_++; return true; }
		vert.resize(nv); idx.resize((size_t)nt * 4); if (!Rd(pv, vert.data(), (size_t)nv * 12) || !Rd(pt, idx.data(), (size_t)nt * 8)) return false;
		for (V3& v : vert) v = Mul(v, sc);
		for (uint32_t i = 0; i < nt; i++) { const uint16_t* k = &idx[i * 4]; if (k[0] < nv && k[1] < nv && k[2] < nv) MeshTri(x, lo, hi, vert[k[0]], vert[k[1]], vert[k[2]]); }
		st.meshes++; return true;
	}
	void MeshTri(const Xf& x, V3 lo, V3 hi, V3 a, V3 b, V3 c) { if (!Apart(Min(a, Min(b, c)), Max(a, Max(b, c)), lo, hi)) Tri(toRoot(x(a)), toRoot(x(b)), toRoot(x(c))); }
	bool Strips(uint32_t s, const Xf& x) {                        // hkNiTriStripsShape: the older, unpacked form
		uint32_t arr = 0, n = 0; V3 sc, lo, hi; float k = 0;
		if (!U32(s + 0x98, arr) || !U32(s + 0xA0, n) || !Vec(s + 0x80, sc) || !Rd(kStripScale, &k, 4) || n > 4096 || !(k > 0.0f && k < 10.0f)) return false;
		QueryIn(x, lo, hi); sc = sc * k;
		for (uint32_t i = 0; i < n; i++) {
			uint32_t d = 0, pv = 0, pl = 0, pp = 0; uint16_t ns = 0;
			if (!U32(arr + i * 8, d) || !U32(d + 0x20, pv) || !Rd(d + 0x44, &ns, 2) || !U32(d + 0x48, pl) || !U32(d + 0x4C, pp)) return false;
			std::vector<uint16_t> ls(ns); if (!ns) continue; if (!Rd(pl, ls.data(), ns * 2u)) return false;
			size_t total = 0; for (uint16_t l : ls) total += l; if (!total || total > 400000) continue;
			idx.resize(total); if (!Rd(pp, idx.data(), total * 2)) return false;
			const size_t nv = (size_t)*std::max_element(idx.begin(), idx.end()) + 1; vert.resize(nv); if (!Rd(pv, vert.data(), nv * 12)) return false;
			for (V3& v : vert) v = Mul(v, sc);
			size_t o = 0; for (uint16_t l : ls) { for (int j = 0; j + 2 < l; j++) { const uint16_t a = idx[o + j], b = idx[o + j + 1], c = idx[o + j + 2]; if (a == b || b == c || a == c) continue; if (j & 1) MeshTri(x, lo, hi, vert[a], vert[c], vert[b]); else MeshTri(x, lo, hi, vert[a], vert[b], vert[c]); } o += l; }
		}
		st.meshes++; return true;
	}
	bool Field(uint32_t s, const Xf& x) {                         // hkBSHeightFieldShape: terrain, heights along the shape's own y axis
		int32_t xr = 0, zr = 0, top = 0; uint32_t pv = 0; V3 sc, lo, hi; float add = 0;
		if (!Rd(s + 0x10, &xr, 4) || !Rd(s + 0x14, &zr, 4) || !Vec(s + 0x20, sc) || !U32(s + 0x60, pv) || !Rd(s + 0x64, &top, 4) || !Rd(s + 0x68, &add, 4) || xr < 2 || zr < 2 || xr > 1024 || zr > 1024 || sc.x == 0 || sc.z == 0) return false;
		if (top < zr - 1 || top > 1024) return false;
		QueryIn(x, lo, hi); auto span = [](float a, float b, float s1, int n, int& i0, int& i1) { float u = a / s1, v = b / s1; if (u > v) std::swap(u, v); i0 = (int)std::floor(std::max(0.0f, std::min(u, (float)n))); i1 = (int)std::ceil(std::max(-1.0f, std::min(v, (float)(n - 1)))); };
		int i0, i1, j0, j1; span(lo.x, hi.x, sc.x, xr, i0, i1); span(lo.z, hi.z, sc.z, zr, j0, j1); if (i0 >= i1 || j0 >= j1) return true;
		const int w = i1 - i0 + 1, d = j1 - j0 + 1; std::vector<V3> p((size_t)w * d); vert.resize(w);
		for (int j = 0; j < d; j++) { if (!Rd(pv + (uint32_t)(((top - (j0 + j)) * xr + i0) * 12), vert.data(), w * 12u)) return false; for (int i = 0; i < w; i++) { if (!std::isfinite(vert[i].z)) return false; p[j * w + i] = Mul(V3{ (float)(i0 + i), vert[i].z + add, (float)(j0 + j) }, sc); } }
		for (int j = 0; j + 1 < d; j++) for (int i = 0; i + 1 < w; i++) { const V3 p0 = p[j * w + i], p1 = p[(j + 1) * w + i], p2 = p[j * w + i + 1], p3 = p[(j + 1) * w + i + 1]; MeshTri(x, lo, hi, p0, p1, p2); MeshTri(x, lo, hi, p3, p2, p1); }
		st.terrain++; return true;
	}
	bool Hull(uint32_t s, const Xf& x) {                          // hkpConvexVerticesShape
		V3 h, c; uint32_t rv = 0, n = 0, pp = 0, np = 0;
		if (!Vec(s + 0x20, h) || !Vec(s + 0x30, c) || !U32(s + 0x40, rv) || !U32(s + 0x4C, n) || !U32(s + 0x54, pp) || !U32(s + 0x58, np)) return false;
		if (n < 4 || n > 1024 || np < 4 || np > 1024) { Box(x, c, h); return true; }
		std::vector<float> four((n + 3) / 4 * 12), pl((size_t)np * 4); if (!Rd(rv, four.data(), four.size() * 4) || !Rd(pp, pl.data(), pl.size() * 4)) return false;
		std::vector<V3> v(n); for (uint32_t i = 0; i < n; i++) { const float* b = &four[i / 4 * 12 + i % 4]; v[i] = { b[0], b[4], b[8] }; }
		const float eps = 1e-3f * std::max(0.01f, 2 * std::max(h.x, std::max(h.y, h.z))); const V3 mid = toRoot(x(c)); bool any = false;
		for (uint32_t k = 0; k < np; k++) {
			const V3 nr{ pl[k * 4], pl[k * 4 + 1], pl[k * 4 + 2] }; std::vector<V3> f; V3 m{ 0, 0, 0 };
			for (const V3& q : v) if (std::fabs(dot(nr, q) + pl[k * 4 + 3]) < eps) { f.push_back(q); m = m + q; }
			if (f.size() < 3) continue;
			m = m * (1.0f / f.size()); V3 u = cross(nr, std::fabs(nr.x) < 0.9f ? V3{ 1, 0, 0 } : V3{ 0, 1, 0 }); u = u * (1.0f / std::max(1e-6f, len(u))); const V3 w = cross(nr, u);
			std::sort(f.begin(), f.end(), [&](const V3& a, const V3& b) { return std::atan2(dot(a - m, w), dot(a - m, u)) < std::atan2(dot(b - m, w), dot(b - m, u)); });
			for (size_t i = 1; i + 1 < f.size(); i++) { TriOut(toRoot(x(f[0])), toRoot(x(f[i])), toRoot(x(f[i + 1])), mid); any = true; }
		}
		if (any) st.hulls++; else Box(x, c, h);
		return true;
	}
	bool Shape(uint32_t s, const Xf& x, int depth) {
		uint32_t vt = 0, a = 0, n = 0; float r = 0; V3 p, q; Xf l;
		if (depth > 8 || s < 0x10000 || !U32(s, vt)) return false;
		switch (vt) {
		case kMopp: case kScaledMopp: return U32(s + 0x34, a) && Shape(a, x, depth + 1);
		case kPacked: return Packed(s, x);
		case kStrips: return Strips(s, x);
		case kFieldTree: case kFieldTris: return U32(s + 0x18, a) && Shape(a, x, depth + 1);
		case kField: return Field(s, x);
		case kHull: return Hull(s, x);
		case kList: {
			uint32_t off[8]; if (!U32(s + 0x18, a) || !U32(s + 0x1C, n) || n > 4096 || !Rd(s + 0x50, off, 32)) return false;
			for (uint32_t i = 0; i < n; i++) { uint32_t c = 0; if (i < 256 && !(off[i >> 5] >> (i & 31) & 1)) continue; if (!U32(a + i * 16, c) || !Shape(c, x, depth + 1)) st.bad++; }
			return true; }
		case kXform: return U32(s + 0x14, a) && ReadXf(s + 0x30, l) && Shape(a, Then(x, l), depth + 1);
		case kConvexXform: return U32(s + 0x18, a) && ReadXf(s + 0x20, l) && Shape(a, Then(x, l), depth + 1);
		case kConvexMove: return U32(s + 0x18, a) && Vec(s + 0x20, l.t) && Shape(a, Then(x, l), depth + 1);
		case kBox: if (!Rd(s + 0x10, &r, 4) || !Vec(s + 0x20, p)) return false; Box(x, { 0, 0, 0 }, p + V3{ r, r, r }); return true;
		case kSphere: if (!Rd(s + 0x10, &r, 4) || !(r > 0 && r < 1000)) return false; Box(x, { 0, 0, 0 }, { r, r, r }); return true;
		case kCapsule: {                                          // a box along its axis
			if (!Rd(s + 0x10, &r, 4) || !Vec(s + 0x20, p) || !Vec(s + 0x30, q) || !(r > 0 && r < 1000)) return false;
			V3 d = q - p; const float L = len(d); l.t = (p + q) * 0.5f; if (L > 1e-4f) { d = d * (1 / L); V3 u = cross(d, std::fabs(d.x) < 0.9f ? V3{ 1, 0, 0 } : V3{ 0, 1, 0 }); u = u * (1 / len(u)); l.c[0] = u; l.c[1] = cross(d, u); l.c[2] = d; }
			Box(Then(x, l), { 0, 0, 0 }, { r, r, r + L * 0.5f }); return true; }
		}
		char b[16]; snprintf(b, sizeof b, " %08X", vt); if (st.unknown.size() < 120 && st.unknown.find(b) == std::string::npos) st.unknown += b;
		return true;
	}
	void Body(uint32_t b, uint32_t listed) {                      // listed: the shape it had when the list was made; a body freed since then is passed over
		uint32_t shape = 0, filter = 0; st.bodies++;
		if (!U32(b + 0x10, shape) || !U32(b + 0x2C, filter)) { st.bad++; return; }
		if (!shape) return;
		if (shape != listed) { st.bad++; return; }
		switch (filter & 0x7F) { case 1: case 2: case 3: case 9: case 10: case 13: case 17: case 26: case 28: break; default: return; }   // static, animated static, transparent, trees, props, terrain, ground, small transparent
		Xf x; const size_t before = out.count(); if (!ReadXf(b + 0xF0, x) || !Shape(shape, x, 0)) st.bad++;
		if (out.count() > before) st.near_++;
	}
};
void Island(uint32_t isl, std::vector<StaticsJob::Item>& out) {
	uint32_t a = 0, n = 0; if (!U32(isl + 0x48, a) || !U32(isl + 0x4C, n) || !n || n > 100000) return;
	std::vector<uint32_t> e(n); if (!Rd(a, e.data(), n * 4u)) return;
	for (uint32_t b : e) if (b > 0x10000) { StaticsJob::Item i{ b, 0 }; U32(b + 0x10, i.shape); out.push_back(i); }
}
}

bool StaticsBegin(StaticsJob& j, uint32_t hk) {
	// The game's world is its own subclass, ahkpWorld (0x10C3BC4); hkpWorld itself is 0x10C6714. World +0x20: the island of fixed bodies (hkpSimulationIsland), whose body list is at +0x48 (see 0xD074C0).
	uint32_t vt = 0, vi = 0, fixed = 0; U32(hk, vt); U32(hk + 0x20, fixed); U32(fixed, vi);
	if ((vt != 0x10C3BC4 && vt != 0x10C6714) || vi != 0x10CCF28) { char b[80]; snprintf(b, sizeof b, " world vtable %08X, fixed island %08X vtable %08X", vt, fixed, vi); j.st.unknown = b; return false; }
	j.out.pos.clear(); j.out.tri.clear(); j.list.clear(); j.next = 0; j.done = false;
	Island(fixed, j.list);
	for (uint32_t list : { 0x28u, 0x34u }) {                     // active and inactive islands: doors and other animated statics live there
		uint32_t a = 0, n = 0; if (!U32(hk + list, a) || !U32(hk + list + 4, n) || !n || n > 20000) continue;
		std::vector<uint32_t> is(n); if (Rd(a, is.data(), n * 4u)) for (uint32_t i : is) if (i > 0x10000) Island(i, j.list);
	}
	return true;
}
bool StaticsWork(StaticsJob& j, double ms) {
	if (j.done) return true;
	using Clock = std::chrono::steady_clock; const auto t0 = Clock::now();
	const WorldXform& root = j.root; StaticTris& out = j.out; StaticStats& st = j.st; const float* centre = j.centre;
	Walker w{ out, st, j.maxTris, root.R, V3{ root.T[0], root.T[1], root.T[2] } * (1 / kUnitsPerHavok), j.unitToMetres * kUnitsPerHavok / (root.S != 0 ? root.S : 1.0f) };
	w.qlo = { centre[0] - j.radius, centre[1] - j.radius, centre[2] - j.down }; w.qhi = { centre[0] + j.radius, centre[1] + j.radius, centre[2] + j.up };
	for (int i = 0; i < 8; i++) { const V3 p = mulMV(root.R, V3{ i & 1 ? w.qhi.x : w.qlo.x, i & 2 ? w.qhi.y : w.qlo.y, i & 4 ? w.qhi.z : w.qlo.z } * (1 / w.toM)) + w.T; w.wlo = Min(w.wlo, p); w.whi = Max(w.whi, p); }
	while (j.next < j.list.size()) {
		const StaticsJob::Item i = j.list[j.next++]; w.Body(i.body, i.shape);
		if (ms >= 0 && std::chrono::duration<double, std::milli>(Clock::now() - t0).count() >= ms) return false;
	}
	// The game's meshes stop a body from both sides, Delirium's triangles only from the front: what lies face down under the body is turned over (a second copy would push it from both sides at once).
	for (size_t i = 0, n = out.tri.size(); i < n; i += 3) {
		V3 v[3]; for (int k = 0; k < 3; k++) { const float* p = &out.pos[out.tri[i + k] * 3]; v[k] = { p[0], p[1], p[2] }; }
		const V3 m = (v[0] + v[1] + v[2]) * (1.0f / 3), nr = cross(v[1] - v[0], v[2] - v[0]); if (nr.z > -0.5f * len(nr) || m.z > centre[2] || std::fabs(m.x - centre[0]) > 3.0f || std::fabs(m.y - centre[1]) > 3.0f) continue;
		std::swap(out.tri[i + 1], out.tri[i + 2]); st.flipped++;
	}
	return j.done = true;
}
bool GatherStatics(uint32_t hk, const WorldXform& root, float unitToMetres, const float centre[3], float radius, float up, float down, size_t maxTris, StaticTris& out, StaticStats& st) {
	StaticsJob j; j.root = root; j.unitToMetres = unitToMetres; for (int k = 0; k < 3; k++) j.centre[k] = centre[k]; j.radius = radius; j.up = up; j.down = down; j.maxTris = maxTris;
	const bool ok = StaticsBegin(j, hk); if (ok) StaticsWork(j, -1); out = std::move(j.out); st = j.st; return ok;
}
std::vector<StaticTile> StaticsTiles(const StaticTris& t, const float centre[3], float radius) {
	const size_t n = t.count(); const int k = n < 800 ? 1 : n < 4000 ? 3 : 5; const float size = 2.0f * radius / k; const size_t most = 1200;
	std::vector<StaticTile> cell((size_t)k * k), out;
	for (size_t i = 0; i < n; i++) {
		const float *a = &t.pos[t.tri[i * 3] * 3], *b = &t.pos[t.tri[i * 3 + 1] * 3], *c = &t.pos[t.tri[i * 3 + 2] * 3]; int at[2];
		for (int q = 0; q < 2; q++) {                            // the tile of its point nearest to the centre: a big floor triangle that reaches under the body belongs to the middle
			const float lo = std::min(a[q], std::min(b[q], c[q])), hi = std::max(a[q], std::max(b[q], c[q])), p = std::max(lo, std::min(hi, centre[q]));
			at[q] = std::max(0, std::min(k - 1, (int)std::floor((p - centre[q] + radius) / size)));
		}
		StaticTile& d = cell[at[1] * k + at[0]]; for (const float* v : { a, b, c }) d.pos.insert(d.pos.end(), v, v + 3);
	}
	for (int y = 0; y < k; y++) for (int x = 0; x < k; x++) {
		StaticTile& d = cell[y * k + x]; if (d.pos.empty()) continue;
		const float dx = std::max(0.0f, std::fabs((float)(x - k / 2)) - 0.5f) * size, dy = std::max(0.0f, std::fabs((float)(y - k / 2)) - 0.5f) * size, dist = std::sqrt(dx * dx + dy * dy);
		for (size_t o = 0; o < d.pos.size(); o += most * 9) { StaticTile p; p.dist = dist; p.pos.assign(d.pos.begin() + o, d.pos.begin() + std::min(d.pos.size(), o + most * 9)); out.push_back(std::move(p)); }
	}
	std::stable_sort(out.begin(), out.end(), [](const StaticTile& a, const StaticTile& b) { return a.dist < b.dist; });
	return out;
}
float StaticsBelow(const StaticTris& t, const float p[3], float& facing) {
	float best = -1, under = -1; facing = 0;                       // under: the nearest one seen from below, only reported when no floor faces up within 3 m (a flipped or single-sided thing under the body is not the floor)
	for (size_t i = 0; i < t.tri.size(); i += 3) {
		const float *a = &t.pos[t.tri[i] * 3], *b = &t.pos[t.tri[i + 1] * 3], *c = &t.pos[t.tri[i + 2] * 3];
		const float nz = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]); if (std::fabs(nz) < 1e-9f) continue;
		const float u = ((p[0] - a[0]) * (c[1] - a[1]) - (p[1] - a[1]) * (c[0] - a[0])) / nz, v = ((b[0] - a[0]) * (p[1] - a[1]) - (b[1] - a[1]) * (p[0] - a[0])) / nz;
		if (u < 0 || v < 0 || u + v > 1) continue;
		const float d = p[2] - (a[2] + u * (b[2] - a[2]) + v * (c[2] - a[2])); if (d < 0) continue; float& q = nz > 0 ? best : under; if (q < 0 || d < q) q = d;
	}
	if (best >= 0 && (under < 0 || best < 3.0f)) { facing = 1; return best; }
	if (under >= 0) { facing = -1; return under; }
	facing = best >= 0 ? 1.0f : 0.0f; return best;
}
