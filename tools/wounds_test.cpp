// g++ -std=c++17 -Isrc tools/wounds_test.cpp -o wounds && ./wounds data/fnv_joints.txt [poses.txt]
#include "wounds.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
static int bad = 0;
static void Ok(const char* n, bool ok, float v) { if (!ok) bad++; printf("%-66s %8.3f %s\n", n, v, ok ? "ok" : "WRONG"); }
static V3 J[21];
static const int B[W_BONES] = { 8, 9, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20 }, P[W_BONES] = { -1, 0, 1, 2, 1, 4, 5, 6, 1, 8, 9, 10 };
static WoundSkel Make(float yaw, float size) {                   // the rig's joints in game units, every bone with its own odd rest rotation
	WoundSkel k; k.metre = 70 * size; const Q root = { 0, 0, std::sin(yaw / 2), std::cos(yaw / 2) }; const V3 o{ 1000, -5000, 300 }; auto W = [&](V3 v) { return o + rot(root, v) * k.metre; };
	k.count = W_BONES + 1; k.n[0].p = W(J[7]); k.n[0].w = norm(mul(root, Q{ 0.3f, 0.1f, -0.2f, 0.9f })); k.n[0].ws = size;
	for (int i = 0; i < W_BONES; i++) { WoundNode& n = k.n[i + 1]; k.role[i] = i + 1; n.par = P[i] + 1; n.w = norm(mul(root, norm(Q{ 0.2f * i, 0.5f, -0.1f * i, 0.7f }))); const WoundNode& q = k.n[n.par]; n.l = norm(mul(conj(q.w), n.w)); n.t = rot(conj(q.w), W(J[B[i]]) - q.p) * (1 / size); n.s = 1; n.p = W(J[B[i]]); }
	k.pelvis = W(J[0]); for (int s = 0; s < 2; s++) { k.hip[s] = W(J[s ? 4 : 1]); k.knee[s] = W(J[s ? 5 : 2]); }
	k.update(1);
	for (int s = 0; s < 2; s++) { const int h = k.role[s ? W_RHAND : W_LHAND], f = k.role[s ? W_RFORE : W_LFORE]; const V3 d = wnorm(k.n[h].p - k.n[f].p); k.finger[s] = rot(conj(k.n[h].w), d); k.thumbSide[s] = rot(conj(k.n[h].w), wnorm(wflat(rot(root, V3{ 0, 1, 0 }), d))); k.fingers[s] = true; }
	return k;
}
// A walk or an aim: the arms hang or reach, and swing.
static void Animate(WoundSkel& k, float t, int kind) {
	const WoundAxes a = AxesOf(k);
	for (int s = 0; s < 2; s++) {
		const float g = s ? -1.0f : 1.0f, sw = std::sin(t * 6.0f) * g * 0.45f; const int U = k.role[s ? W_RARM : W_LARM], F = k.role[s ? W_RFORE : W_LFORE];
		k.turn(U, a.fwd, -g * 0.95f); k.turn(U, a.right, kind == 0 ? sw : 1.2f + sw * 0.1f); k.turn(F, a.right, kind == 0 ? 0.3f + 0.25f * std::sin(t * 6.0f + g) : 0.25f);
	}
}
int main(int argc, char** argv) {
	FILE* f = argc > 1 ? fopen(argv[1], "r") : nullptr; if (!f) return 2; for (auto& j : J) if (fscanf(f, "%f %f %f", &j.x, &j.y, &j.z) != 3) return 2; fclose(f);
	FILE* out = argc > 2 ? fopen(argv[2], "w") : nullptr;
	struct Case { const char* n; int part; float lat; int free; };
	const Case C[] = { { "belly, both free", 8, 0, 3 }, { "right chest", 9, 0.1f, 3 }, { "chest, left only", 10, 0.1f, 1 }, { "hips", 0, -0.08f, 1 }, { "left shoulder", 13, 0, 3 }, { "left upper arm", 14, 0, 3 }, { "right forearm, left only", 19, 0, 1 }, { "right forearm, both", 19, 0, 3 }, { "left thigh", 1, 0, 3 }, { "neck", 11, 0, 3 }, { "head", 12, 0, 3 }, { "left thigh, right only", 1, 0, 2 }, { "left arm, left only", 14, 0, 1 } };
	float stretch = 0, jump = 0, miss = 0, ease = 0, back = 1e9f, deep = 1e9f; bool nan = false; const char *jn = "", *mn = "", *en = "", *dn = "";
	for (const Case& c : C) for (int kind = 0; kind < 2; kind++) {
		const int h = HandsFor(c.part, c.lat, c.free); float worst = 0; Q last[W_BONES]{}; bool first = true;
		for (int q = 0; q < 2; q++) {
			first = true;
			for (float t = 0; t < 2.0f; t += 1 / 60.0f) {
				WoundSkel k = Make(0.7f, kind ? 1.3f : 1.0f); Animate(k, t, kind); WoundSkel was = k; WoundPlan w; w.part = c.part; w.lateral = c.lat; w.hunch = 20; const float e = q ? wsteps(0, 1, std::fabs(t - 1) / 0.35f > 1 ? 0 : 1 - std::fabs(t - 1) / 0.35f) : 1; w.hand[0] = h & 1 ? e : 0; w.hand[1] = h & 2 ? e : 0;
				HurtPose(k, w); const WoundAxes a = AxesOf(k);
				for (int i = 0; i < W_BONES; i++) {
					const V3 p = k.at(i); if (!std::isfinite(p.x + p.y + p.z + k.n[i + 1].l.w)) nan = true;
					if (P[i] >= 0) stretch = std::max(stretch, std::fabs(len(p - k.at(P[i])) - len(was.at(i) - was.at(P[i]))) / k.metre);
					const Q x = k.n[i + 1].l; if (!first) { const float d = 2 * std::acos(std::min(1.0f, std::fabs(x.x * last[i].x + x.y * last[i].y + x.z * last[i].z + x.w * last[i].w))) * 57.3f; float& top = q ? ease : jump; if (d > top) { top = d; (q ? en : jn) = c.n; } } last[i] = x;
				}
				first = false;
				if (!q) for (int s = 0; s < 2; s++) if (w.hand[s] > 0) {
					V3 spot, in; SpotFor(k, a, w, s, spot, in); if (c.part >= 13 && s != SideOf(c.part)) { const float z = dot(spot - k.pelvis, a.fwd) / k.metre; if (z < 0.14f) spot = spot + a.fwd * ((0.14f - z) * k.metre); } const int H = k.role[s ? W_RHAND : W_LHAND]; const V3 palm = k.n[H].p + rot(k.n[H].w, k.finger[s]) * (0.085f * k.metre); const float m = len(palm - spot) / k.metre; worst = std::max(worst, m); if (m > miss) { miss = m; mn = c.n; }
					for (int r : { s ? W_RFORE : W_LFORE, s ? W_RHAND : W_LHAND }) { const V3 d = k.at(r) - wmix(k.pelvis, k.at(W_NECK), 0.45f); const V3 g = wflat(d, a.up); const float side = dot(g, a.right) / 0.17f, fr = dot(g, a.fwd) / 0.12f, e2 = std::sqrt(side * side + fr * fr) / k.metre, z = dot(k.at(r) - k.pelvis, a.up) / len(k.at(W_NECK) - k.pelvis); if (z > 0 && z < 0.9f && e2 < deep) { deep = e2; dn = c.n; } }
					const V3 u = k.at(s ? W_RFORE : W_LFORE) - k.at(s ? W_RARM : W_LARM), fo = k.at(s ? W_RHAND : W_LHAND) - k.at(s ? W_RFORE : W_LFORE); back = std::min(back, 180 - std::acos(std::max(-1.0f, std::min(1.0f, dot(wnorm(u), wnorm(fo))))) * 57.3f);
				}
				if (out && !q && std::fabs(t - 0.5f) < 0.008f) { fprintf(out, "%s%s\n", c.n, kind ? " (aim)" : " (walk)"); const Q un{ 0, 0, std::sin(-0.35f), std::cos(-0.35f) }; auto put = [&](V3 p) { p = rot(un, p - k.pelvis) * (1 / k.metre); fprintf(out, "%f %f %f\n", p.x, p.y, p.z); }; put(k.pelvis); for (int s = 0; s < 2; s++) { put(k.hip[s]); put(k.knee[s]); } for (int i = 0; i < W_BONES; i++) put(k.at(i)); for (int s = 0; s < 2; s++) { const int H = k.role[s ? W_RHAND : W_LHAND]; put(k.n[H].p + rot(k.n[H].w, k.finger[s]) * (0.15f * k.metre)); } }
			}
		}
		printf("  %-28s %-5s hands %d  palm off the spot by at most %.3f m\n", c.n, kind ? "aim" : "walk", h, worst);
	}
	Ok("no broken numbers", !nan, 0); Ok("bones keep their length (m)", stretch < 0.002f, stretch);
	printf("  worst: %s | %s | %s | %s\n", jn, en, mn, dn);
	Ok("held: biggest turn of a bone in one frame (degrees)", jump < 8, jump); Ok("on its way: biggest turn in one frame (degrees)", ease < 20, ease);
	Ok("palm reaches the wound (m)", miss < 0.07f, miss); Ok("sharpest elbow (degrees between the bones)", back > 25, back); Ok("elbow and wrist stay out of the trunk (1 = its surface)", deep > 0.95f, deep);
	{ WoundSkel k = Make(0, 1), w = k; Animate(k, 0, 1); const V3 b0 = wnorm(k.at(W_RHAND) - k.at(W_RARM)); WoundPlan p; p.hunch = 20; p.level = true; HurtPose(k, p); Ok("hunched with a gun out: the arm still points the same way", dot(b0, wnorm(k.at(W_RHAND) - k.at(W_RARM))) > 0.999f, dot(b0, wnorm(k.at(W_RHAND) - k.at(W_RARM)))); Ok("and the neck went forwards (m)", (k.at(W_NECK) - w.at(W_NECK)).y > 3, (k.at(W_NECK) - w.at(W_NECK)).y / 70); }
	struct H { const char* n; int type; bool out; int act; bool tog; int want; };
	for (const H& h : { H{ "rifle put away", 5, false, -1, false, 3 }, H{ "unarmed", -1, true, -1, false, 3 }, H{ "pistol", 3, true, -1, false, 1 }, H{ "pistol, firing", 3, true, 2, false, 1 }, H{ "pistol in both hands", 3, true, -1, true, 0 }, H{ "rifle", 5, true, -1, false, 0 }, H{ "minigun", 8, true, -1, false, 0 }, H{ "sledgehammer", 2, true, -1, false, 0 }, H{ "knife", 1, true, -1, false, 1 }, H{ "knife, striking", 1, true, 2, false, 0 }, H{ "pistol, reloading", 3, true, 9, false, 0 }, H{ "drawing", 3, false, 0, false, 0 }, H{ "throwing", 10, true, 6, false, 0 }, H{ "nothing going on, grenade", 10, true, -1, false, 1 } }) Ok(h.n, FreeHands(h.type, h.out, h.act, h.tog) == h.want, (float)FreeHands(h.type, h.out, h.act, h.tog));
	if (out) fclose(out); printf("%d failed\n", bad); return bad != 0;
}
