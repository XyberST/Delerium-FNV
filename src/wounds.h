// Living people who are badly hurt: a hand on the wound and a hunched back, laid over whatever the game's animation does. This file is only the sums (tools/wounds_test.cpp runs them); observe.cpp reads and writes the game.
#pragma once
#include <algorithm>
#include <cmath>
#include "mathx.h"
enum WoundBone { W_SPINE1, W_SPINE2, W_NECK, W_HEAD, W_LCLAV, W_LARM, W_LFORE, W_LHAND, W_RCLAV, W_RARM, W_RFORE, W_RHAND, W_BONES };
// The upper body from the first spine joint up. Node 0 is what that joint hangs on and never moves; parents come before their children.
struct WoundNode { int par = -1; Q l{ 0, 0, 0, 1 }, w{ 0, 0, 0, 1 }; V3 t{ 0, 0, 0 }, p{ 0, 0, 0 }; float s = 1, ws = 1; bool moved = false; };
struct WoundSkel {
	WoundNode n[48]; int count = 0, role[W_BONES];                       // role: which node is which bone
	V3 pelvis{ 0, 0, 0 }, hip[2]{}, knee[2]{};                           // below it, only read. 0 = left
	V3 finger[2]{}, thumbSide[2]{}; bool fingers[2] = { false, false };  // in the hand's own frame: where the fingers point and the thumb's side
	float metre = 70.0f;                                                 // world units in a metre for this person
	void update(int from) { for (int i = std::max(1, from); i < count; i++) { const WoundNode& q = n[n[i].par]; n[i].w = norm(mul(q.w, n[i].l)); n[i].ws = q.ws * n[i].s; n[i].p = q.p + rot(q.w, n[i].t * q.ws); } }
	void face(int i, Q w) { n[i].l = norm(mul(conj(n[n[i].par].w), w)); n[i].moved = true; update(i); }          // points a bone in the world
	void turn(int i, V3 axis, float a) { const float s = std::sin(a * 0.5f); face(i, norm(mul(Q{ axis.x * s, axis.y * s, axis.z * s, std::cos(a * 0.5f) }, n[i].w))); }
	const V3& at(int r) const { return n[role[r]].p; }
};
struct WoundPlan {
	int part = 10; float lateral = 0;                                    // rig part that was hit; how far beside the middle of the trunk the hand goes (m, + = right)
	float hunch = 0, hand[2] = { 0, 0 };                                 // degrees of hunch, and how far each hand is on its way (0 to 1)
	bool level = false;                                                  // a weapon is out: the arms stay pointed where the animation points them
};
inline V3 wnorm(V3 a) { const float l = len(a); return l > 1e-6f ? a * (1.0f / l) : V3{ 0, 0, 0 }; }
inline V3 wflat(V3 a, V3 n) { return a - n * dot(a, n); }
inline V3 wmix(V3 a, V3 b, float t) { return a + (b - a) * t; }
inline Q wslerp(Q a, Q b, float t) { if (a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0) b = { -b.x, -b.y, -b.z, -b.w }; const float c = std::min(1.0f, a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w), h = std::acos(c), s = std::sin(h); if (s < 1e-3f) return norm(Q{ a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t }); const float x = std::sin((1 - t) * h) / s, y = std::sin(t * h) / s; return norm(Q{ a.x * x + b.x * y, a.y * x + b.y * y, a.z * x + b.z * y, a.w * x + b.w * y }); }
inline Q wframe(V3 x, V3 z) { const V3 y = cross(z, x); const float R[9] = { x.x, y.x, z.x, x.y, y.y, z.y, x.z, y.z, z.z }; return fromMat(R); }       // the turn that puts x and z (at right angles) where they are
inline float wsteps(float a, float b, float x) { const float t = std::max(0.0f, std::min(1.0f, (x - a) / (b - a))); return t * t * (3 - 2 * t); }
struct WoundAxes { V3 up, right, fwd; };
inline WoundAxes AxesOf(const WoundSkel& k) { WoundAxes a; a.up = wnorm(k.at(W_NECK) - k.pelvis); a.right = wnorm(wflat(k.at(W_RARM) - k.at(W_LARM), a.up)); a.fwd = cross(a.up, a.right); return a; }
inline bool IsArm(int part, int side) { return side == 0 ? part >= 13 && part <= 16 : part >= 17 && part <= 20; }
inline int SideOf(int part) { return part >= 1 && part <= 3 ? 0 : part >= 4 && part <= 6 ? 1 : IsArm(part, 0) ? 0 : IsArm(part, 1) ? 1 : -1; }
// Which hands go to the wound when 'free' ones may. Bit 0 left, bit 1 right.
inline int HandsFor(int part, float lateral, int free) {
	const int s = SideOf(part);
	if (part >= 13) {                                                     // an arm: the other hand holds it, and below the shoulder it is also carried against the belly
		const bool low = part != 13 && part != 17; int h = free & (1 << (1 - s)); if ((low || !h) && (free & (1 << s))) h |= 1 << s; return h;
	}
	const int want = s >= 0 ? s : lateral > 0 ? 1 : 0;
	if (free & (1 << want)) return 1 << want;
	return part >= 1 && part <= 6 ? 0 : free;                             // the far leg is out of the other hand's reach
}
// Where the middle of the palm goes and which way it presses.
inline void SpotFor(const WoundSkel& k, const WoundAxes& a, const WoundPlan& w, int side, V3& spot, V3& in) {
	const float m = k.metre; const V3 out = side == 0 ? a.right * -1.0f : a.right; const int hurt = SideOf(w.part);
	static const int up[2] = { W_LARM, W_RARM }, fo[2] = { W_LFORE, W_RFORE }, ha[2] = { W_LHAND, W_RHAND };
	in = a.fwd * -1.0f;
	auto trunk = [&](float f, float lat, float deep) { return wmix(k.pelvis, k.at(W_NECK), f) + a.fwd * (deep * m) + a.right * (lat * m); };
	if (w.part >= 13) {
		if (side == hurt) { spot = trunk(0.45f, side == 0 ? 0.02f : -0.02f, 0.19f); return; }
		const bool low = w.part == 15 || w.part == 16 || w.part == 19 || w.part == 20;
		if (w.part == 13 || w.part == 17) { spot = k.at(up[hurt]) + a.fwd * (0.10f * m) + out * (0.04f * m); return; }
		const V3 e = k.at(fo[hurt]) - k.at(up[hurt]); spot = k.at(up[hurt]) + e * (low ? 0.75f : 0.5f) + wnorm(wflat(a.fwd, wnorm(e))) * (0.075f * m);
		if (low) spot = wmix(spot, wmix(k.at(fo[hurt]), k.at(ha[hurt]), 0.55f) + a.fwd * (0.06f * m), w.hand[hurt]);
		return;
	}
	if (w.part >= 1 && w.part <= 6) { const V3 e = k.knee[hurt] - k.hip[hurt]; const V3 n = wnorm(wflat(a.fwd + out * 0.5f, wnorm(e))); spot = k.hip[hurt] + e * (w.part == 1 || w.part == 4 ? 0.34f : 0.45f) + n * (0.11f * m); in = n * -1.0f; return; }
	if (w.part == 12) { in = out * -1.0f; spot = k.at(W_HEAD) + a.up * (0.09f * m) + out * (0.11f * m) + a.fwd * (0.02f * m); return; }
	if (w.part == 11) { in = wnorm(out * -1.0f - a.fwd * 0.6f); spot = wmix(k.at(W_NECK), k.at(W_HEAD), 0.4f) - in * (0.09f * m); return; }
	const float f = w.part == 0 ? 0.14f : w.part == 7 ? 0.27f : w.part == 8 ? 0.42f : w.part == 9 ? 0.62f : 0.76f;
	spot = trunk(f, w.lateral, 0.19f);
}
// One arm onto its spot: the elbow bends the way it can, out and down, and the palm is laid on the body.
inline void ArmOnto(WoundSkel& k, const WoundAxes& a, int side, V3 spot, V3 in, float weight) {
	if (weight <= 0.001f) return;
	const int U = k.role[side ? W_RARM : W_LARM], F = k.role[side ? W_RFORE : W_LFORE], H = k.role[side ? W_RHAND : W_LHAND]; const Q l0[3] = { k.n[U].l, k.n[F].l, k.n[H].l };
	const V3 S = k.n[U].p, u0 = wnorm(k.n[F].p - S), f0 = wnorm(k.n[H].p - k.n[F].p), out = side ? a.right : a.right * -1.0f; const float la = len(k.n[F].p - S), lb = len(k.n[H].p - k.n[F].p); if (la < 1e-3f || lb < 1e-3f) return;
	// the elbow's hinge: the axis the animation bends it about, or, for a nearly straight arm, the one that bends it forwards
	V3 h0 = cross(u0, f0); if (len(h0) < 0.15f) { const V3 x = cross(u0, a.fwd); if (len(h0) < 0.05f || dot(h0, x) <= 0) h0 = x; } h0 = wnorm(wflat(h0, u0)); if (len(h0) < 0.5f) return;
	const float over = wsteps(0.22f, 0.40f, dot(spot - S, out) * -1.0f / k.metre);       // reaching across the chest: the elbow comes round the front
	const V3 pole = out * (0.75f - 0.35f * over) - a.up * 0.75f + a.fwd * (1.3f * over - 0.1f); V3 wrist = spot, u{}, f{};
	for (int it = 0; it < 4; it++) {                                      // the wrist is a palm's length short of the spot, along the forearm
		V3 d = wrist - S; float D = len(d); const float top = (la + lb) * 0.985f, low = std::fabs(la - lb) + 0.05f * k.metre; d = wnorm(d); D = std::max(low, std::min(D, top));
		const float c = std::max(-1.0f, std::min(1.0f, (la * la + D * D - lb * lb) / (2 * la * D))); const V3 side_ = wnorm(wflat(pole, d)), e = S + d * (la * c) + side_ * (la * std::sqrt(1 - c * c)), w = S + d * D;
		u = wnorm(e - S); f = wnorm(w - e); wrist = spot - wnorm(wflat(f, in) + f * 0.25f) * (0.085f * k.metre);
	}
	V3 h = cross(u, f); if (len(h) < 0.02f) h = wflat(h0, u); h = wnorm(wflat(h, u));
	const V3 hf0 = wnorm(wflat(h0, f0)), hf = wnorm(wflat(h, f));
	const Q wf = mul(mul(wframe(f, hf), conj(wframe(f0, hf0))), k.n[F].w), wh = mul(mul(wf, conj(k.n[F].w)), k.n[H].w);
	k.face(U, norm(mul(mul(wframe(u, h), conj(wframe(u0, h0))), k.n[U].w))); k.face(F, norm(wf)); k.face(H, norm(wh));
	if (k.fingers[side]) {                                                // the palm: forearm and wrist share the twist, then the wrist bends onto the body
		auto palm = [&] { const V3 g = rot(k.n[H].w, k.finger[side]), t = rot(k.n[H].w, k.thumbSide[side]); return wnorm(cross(g, t)) * (side ? -1.0f : 1.0f); };
		const V3 x = wnorm(wflat(palm(), f)), y = wnorm(wflat(in, f)); const float lim = 1.9f; float t = std::atan2(dot(cross(x, y), f), dot(x, y)); t = std::max(-lim, std::min(lim, t));
		k.turn(F, f, t * 0.5f); k.turn(H, f, t * 0.5f);
		const V3 n = palm(), ax = cross(n, in); const float an = std::atan2(len(ax), dot(n, in)); if (len(ax) > 1e-3f) k.turn(H, wnorm(ax), std::min(an, 0.8f));
	}
	if (weight < 0.999f) { k.n[U].l = wslerp(l0[0], k.n[U].l, weight); k.n[F].l = wslerp(l0[1], k.n[F].l, weight); k.n[H].l = wslerp(l0[2], k.n[H].l, weight); k.update(U); }
}
inline void HurtPose(WoundSkel& k, const WoundPlan& w) {
	WoundAxes a = AxesOf(k); const int s = SideOf(w.part);
	if (w.hunch > 0.05f) {
		const float d = w.hunch * 0.01745f; const V3 ax = wnorm(a.right * -1.0f + a.fwd * (s < 0 ? 0.0f : s == 0 ? -0.3f : 0.3f));     // forwards, and over the side that hurts
		const Q lw = k.n[k.role[W_LCLAV]].w, rw = k.n[k.role[W_RCLAV]].w; k.turn(k.role[W_SPINE1], ax, d * 0.5f); k.turn(k.role[W_SPINE2], ax, d * 0.5f); k.turn(k.role[W_NECK], ax, -d * 0.55f);          // eyes stay on the fight
		if (w.level) { k.face(k.role[W_LCLAV], lw); k.face(k.role[W_RCLAV], rw); }
		a = AxesOf(k);
	}
	const int first = s >= 0 && w.part >= 13 ? s : 0;                        // the hurt arm first, the other one takes hold of it
	for (int j = 0; j < 2; j++) {
		const int side = j ? 1 - first : first; if (w.hand[side] <= 0.001f) continue; V3 spot, in; SpotFor(k, a, w, side, spot, in);
		if (w.part >= 13 && side != s) { const float z = dot(spot - k.pelvis, a.fwd) / k.metre; if (z < 0.14f) spot = spot + a.fwd * ((0.14f - z) * k.metre); }       // an arm that swings back is not followed behind the body
		 ArmOnto(k, a, side, spot, in, w.hand[side]); }
}
// What the hands are free for. type: the weapon's type (hitdata.h), -1 none; action: the game's current animation action, -1 none.
inline int FreeHands(int type, bool out, int action, bool handsTogether) {
	if (action == 0 || action == 1 || (action >= 5 && action <= 10) || action == 12 || action == 13) return 0;      // drawing, putting away, throwing, blocking, staggering, reloading, dodging, an idle or a script's own animation
	if (!out) return 3;
	if (type <= 2 && action >= 2 && action <= 4) return 0;                                       // a blow is being struck
	if (type == 2 || (type >= 5 && type <= 9)) return 0;
	if (type <= 0) return 3;
	return handsTogether ? 0 : 1;                                                               // the left one, unless it steadies the gun
}
