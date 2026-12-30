#include "couple.h"
#include <algorithm>

static V3 Cap(V3 a, float m) { const float l = len(a); return l > m ? a * (m / l) : a; }
static V3 Turn(Q to, Q from) {                        // rotation vector from one to the other
	Q d = mul(to, conj(from)); if (d.w < 0) d = { -d.x, -d.y, -d.z, -d.w };
	const float s = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z); if (s < 1e-6f) return { 0, 0, 0 };
	return V3{ d.x, d.y, d.z } * (2.0f * std::atan2(s, d.w) / s);
}
static Q Turned(Q q, V3 r) { const float a = len(r); if (a < 1e-6f) return q; const float s = std::sin(a * 0.5f) / a; return norm(mul(Q{ r.x * s, r.y * s, r.z * s, std::cos(a * 0.5f) }, q)); }

// Holds up a body that is fighting to stay on its feet. It adds the same speed to every part and a turn about the middle, never more than a bit over 1 g, so the steps and the stumbling stay the engine's own.
static void HoldUp(CoupleBody& b, CouplePart* real, const bool* has, float dt, float share) {
	const float foot = std::min(real[3].p.z, real[6].p.z), h = real[0].p.z - foot;
	if (b.stand <= 0) { const float l = len(real[0].p - real[1].p) + len(real[1].p - real[2].p) + len(real[2].p - real[3].p), r = len(real[0].p - real[4].p) + len(real[4].p - real[5].p) + len(real[5].p - real[6].p); b.stand = 0.9f * std::max(l, r); }
	V3 c{ 0, 0, 0 }, m{ 0, 0, 0 }, L{ 0, 0, 0 }; float n = 0, I = 0;
	for (int i = 0; i < 21; i++) if (has[i]) { c = c + real[i].p; m = m + real[i].v; n += 1; }
	if (n < 6) return; c = c * (1.0f / n); m = m * (1.0f / n);
	for (int i = 0; i < 21; i++) if (has[i]) { const V3 y = real[i].p - c; L = L + cross(y, real[i].v - m); I += dot(y, y); }
	if (foot > 0.45f || m.z < -2.5f) return;                                                     // off the ground (the floor it died on is at 0): nothing to stand on, so nothing holds it
	const float lift = h < b.stand ? std::max(0.0f, std::min(12.0f, 80.0f * (b.stand - h) - 12.0f * m.z)) * share * dt : 0.0f;
	V3 up = real[11].p - (real[3].p + real[6].p) * 0.5f; const float ul = len(up); if (ul < 0.2f) return; up = up * (1.0f / ul);
	V3 a = V3{ up.y, -up.x, 0 } * 40.0f - L * (1.5f / std::max(0.1f, I)) * 9.0f; a.z = 0; a = Cap(a, 20.0f * share) * dt; b.helped += lift;
	V3 push{ -m.x, -m.y, 0 }; const float vh = len(push); push = vh > 1.0f ? push * (std::min(vh - 1.0f, 5.0f * share * dt) / vh) : V3{ 0, 0, 0 }; push.z = lift;      // held up, it would run on for metres: anything over a walk is slowed down
	b.owedPush = b.owedPush + push; b.owedTurn = b.owedTurn + a;
	for (int i = 0; i < 21; i++) if (has[i]) { real[i].v = real[i].v + cross(a, real[i].p - c) + push; real[i].w = real[i].w + a; }
}
// Both hands to the belly: a soft spring on the hands (and half of it on the forearms), so the arms wrap around it however the body lies.
static void Clutch(CouplePart* p, const bool* has, float dt, float share) {
	const V3 left = p[14].p - p[18].p, up = p[10].p - p[7].p; V3 fwd = cross(left, up); const float l = len(fwd), w = len(left); if (l < 1e-3f || w < 1e-3f) return; fwd = fwd * (1.0f / l);
	const V3 belly = (p[7].p + p[8].p) * 0.5f + fwd * 0.12f, bv = p[8].v;
	for (int k = 0; k < 2; k++) {
		const int hand = k ? 20 : 16, fore = hand - 1; if (has && !has[hand]) continue;
		const V3 to = belly + left * ((k ? -0.05f : 0.05f) / w) - p[hand].p, a = Cap(to * 150.0f - (p[hand].v - bv) * 18.0f, 45.0f * share) * dt;
		p[hand].v = p[hand].v + a; if (!has || has[fore]) p[fore].v = p[fore].v + a * 0.5f;
	}
}
// A body lying on the floor is rolled onto its side: face down or flat on its back the floor keeps it straight, and it cannot curl up.
static void RollToSide(CouplePart* p, const bool* has, float dt, float share) {
	V3 up = p[10].p - p[0].p, left = p[14].p - p[18].p; const float ul = len(up), wl = len(left); if (ul < 0.1f || wl < 0.05f) return; up = up * (1.0f / ul); left = left * (1.0f / wl);
	if (std::fabs(up.z) > 0.75f || p[10].p.z - std::min(p[3].p.z, p[6].p.z) > 0.8f) return;    // still upright
	V3 fwd = cross(left, up); const float l = len(fwd); if (l < 0.1f) return; fwd = fwd * (1.0f / l);
	V3 c{ 0, 0, 0 }; float n = 0, w = 0; for (int i = 0; i < 21; i++) if (!has || has[i]) { c = c + p[i].p; n += 1; if (i >= 7 && i <= 10) w += dot(p[i].w, up) * 0.25f; } if (n < 6) return; c = c * (1.0f / n);
	// Turning about 'up' changes fwd.z by left.z, so this turns it by the shorter way until its front is level: on its side. Lifting a man off his front takes about 30 rad/s2.
	const float side = left.z >= 0 ? 1.0f : -1.0f, most = 45.0f, spin = std::max(-most, std::min(most, -fwd.z * side * 70.0f - w * 12.0f)) * share * dt; const V3 t = up * spin;
	for (int i = 0; i < 21; i++) if (!has || has[i]) { p[i].v = p[i].v + cross(t, p[i].p - c); p[i].w = p[i].w + t; }
}
void PainAlone(CouplePart* sim, float dt, float clutch, float side) {
	if (clutch > 0) Clutch(sim, nullptr, dt, clutch);
	if (side > 0) RollToSide(sim, nullptr, dt, side);
}
float Couple(const CoupleCfg& c, CoupleBody& b, CouplePart* sim, CouplePart* real, const bool* has, float dt, float back, bool limp, bool first, V3 gravity, float* worst, int* worstPart) {
	float sum = 0, mx = 0, speed = 0; int n = 0, mp = -1; V3 e[21], r[21];
	b.age = back > 0 || first ? 0.0f : b.age + dt;                                               // the engine does not step every frame: between its steps the target goes on at its last speed
	for (int i = 0; i < 21; i++) if (has[i]) { e[i] = sim[i].p + sim[i].v * b.age - real[i].p; r[i] = Turn(b.age > 0 ? Turned(sim[i].q, sim[i].w * b.age) : sim[i].q, real[i].q); const float l = len(e[i]); sum += l; speed += len(sim[i].v); n++; if (l > mx) { mx = l; mp = i; } }
	if (worst) *worst = mx;
	if (worstPart) *worstPart = mp;
	if (!n) return 0;
	float k = 1.0f; if (limp) k = c.calm + (1.0f - c.calm) * std::min(1.0f, std::max(0.0f, (speed / n - 0.15f) / 0.35f));   // a limp body that hardly moves is left to lie
	b.strength += (k - b.strength) * std::min(1.0f, dt / (limp ? 0.6f : 0.2f));
	if (b.known && c.give < 1.0f) { float knock = 0; V3 m{ 0, 0, 0 }; for (int i = 0; i < 21; i++) if (has[i]) m = m + (real[i].v - b.expect[i]) * (1.0f / n); knock = std::sqrt(m.x * m.x + m.y * m.y);   // sideways only: landing is not a wall
		if (knock > 0.5f) { b.strength = std::min(b.strength, limp ? c.give : std::max(c.give, 0.85f)); b.knocks++; } }   // one that is still on its feet keeps most of its strength: a planted foot or a bullet jolts it just as much as a wall, and losing the muscles for half a second is a fall
	const float mean = sum / n, near = c.lost > 0 ? std::min(1.0f, std::max(0.0f, (c.lost - mean) / (c.lost * 0.4f))) : 1.0f, carry = (limp ? b.strength : 1.0f) * near;   // carry: how much of its own weight it holds up
	k = b.strength * near;      // Delirium is somewhere the body cannot go (or the other way round): do not drag it there
	const bool pull = back > 0 && !first; const float f = pull ? 1.0f - std::exp(-back / std::max(0.02f, c.back)) : 0.0f; V3 gv[21], gw[21];
	for (int i = 0; i < 21; i++) if (has[i]) {
		CouplePart& o = real[i]; const CouplePart& s = sim[i]; const V3 v0 = o.v, w0 = o.w;
		const V3 dv = s.v + Cap(e[i] * (1.0f / std::max(0.02f, c.tau)), c.close) - v0, dw = s.w + Cap(r[i] * (1.0f / std::max(0.02f, c.tauAngular)), c.closeAngular) - w0;
		if (first) { o.v = v0 + dv; o.w = w0 + dw; }
		else { o.v = v0 + Cap(dv, c.push * dt * k) - gravity * (dt * carry); o.w = w0 + Cap(dw, c.pushAngular * dt * k); }   // the muscles carry the weight the game is about to add
		gv[i] = v0 - s.v; gw[i] = w0 - s.w;
		if (pull) {                     // and Delirium comes back to the real body (its speed before this push)
			const float l = len(e[i]), far = l > c.slack ? (l - c.slack) / l : 0.0f;
			sim[i].p = s.p - e[i] * (f * far); sim[i].q = Turned(s.q, r[i] * (-f * c.backTurn));
			sim[i].v = s.v + (v0 - s.v) * f; sim[i].w = s.w + (w0 - s.w) * (f * c.backTurn);
		}
	}
	b.apart = c.lost > 0 && mean > c.lost ? b.apart + dt : 0.0f; b.since += dt;
	if (pull && b.apart > c.lostFor && b.since > c.lostGap) {                                  // lost: it goes on from the real body, at the real body's speed
		for (int i = 0; i < 21; i++) {
			int k1 = i; if (!has[i]) { float bd = 1e9f; for (int j = 0; j < 21; j++) if (has[j]) { const float d = len(real[j].p - real[i].p); if (d < bd) { bd = d; k1 = j; } } }
			sim[i].p = real[i].p; sim[i].q = real[i].q; sim[i].w = real[k1].w; sim[i].v = real[k1].v + cross(real[k1].w, real[i].p - real[k1].p);
		}
		b.apart = 0; b.since = 0; b.moved++;
	} else if (pull) {
		for (int i = 0; i < 21; i++) if (!has[i]) {                // parts the game has no body for (the pelvis among them) go along with their neighbours
			V3 tr{ 0, 0, 0 }, tv{ 0, 0, 0 }, tw{ 0, 0, 0 }; int m = 0;
			for (int j = 0; j < 21; j++) if (has[j] && (b.parent[j] == i || b.parent[i] == j)) { tr = tr + r[j]; tv = tv + gv[j]; tw = tw + gw[j]; m++; }
			if (!m) continue; const float k1 = f / m;
			sim[i].q = Turned(sim[i].q, tr * (-k1 * c.backTurn)); sim[i].v = sim[i].v + tv * k1; sim[i].w = sim[i].w + tw * (k1 * c.backTurn);
		}
		V3 want[21], off{ 0, 0, 0 }; for (int i = 0; i < 21; i++) want[i] = sim[i].p;
		for (int i = 0; i < 21; i++) { const int p = b.parent[i]; if (p >= 0 && p < i) sim[i].p = sim[p].p + rot(sim[p].q, b.toParentJoint[i]) - rot(sim[i].q, b.toJoint[i]); }   // its joints stay together
		for (int i = 0; i < 21; i++) if (has[i]) off = off + (want[i] - sim[i].p) * (1.0f / n);
		for (int i = 0; i < 21; i++) sim[i].p = sim[i].p + off;     // the chain hangs off the pelvis, which may have no body: the whole of it is put where the real bodies are
	}
	if (pull) {                                                                                 // Delirium gets the same help, or it stays down with its knees bent and drags the real body back to it
		V3 q{ 0, 0, 0 }; for (int i = 0; i < 21; i++) q = q + sim[i].p * (1.0f / 21.0f);
		if (!limp) for (int i = 0; i < 21; i++) { sim[i].v = sim[i].v + cross(b.owedTurn, sim[i].p - q) + b.owedPush; sim[i].w = sim[i].w + b.owedTurn; }
		b.owedPush = b.owedTurn = V3{ 0, 0, 0 };
		if (c.clutch > 0) Clutch(sim, nullptr, back, c.clutch);
		if (c.side > 0) RollToSide(sim, nullptr, back, c.side);
	}
	if (c.clutch > 0 && !first) Clutch(real, has, dt, c.clutch);
	if (c.side > 0 && !first) RollToSide(real, has, dt, c.side);
	if (c.hold > 0 && !limp && !first) HoldUp(b, real, has, dt, c.hold);
	for (int i = 0; i < 21; i++) b.expect[i] = real[i].v + gravity * dt;
	b.known = true; return sum / n;
}
int MakeWay(CoupleBody& b, const Walker* w, int n, CouplePart* sim, CouplePart* real, const bool* has, float dt, bool stepped) {
	V3 c{ 0, 0, 0 }, sum{ 0, 0, 0 }, dv[21]{}; float m = 0; int hit = 0; bool in[21]{}; if (dt <= 0) return 0;
	for (int i = 0; i < 21; i++) if (!has || has[i]) { c = c + real[i].p; m += 1; }
	if (n > 0 && m > 0) { c = c * (1.0f / m);
		for (int i = 0; i < 21; i++) if (!has || has[i]) {
			// The last push had no effect: a wall or a piece of furniture is behind it. It is pressed less and less, so it is not forced through, and the living character walks over it.
			if (b.asked[i] > 0.3f && dot(real[i].v, b.askedTo[i]) < 0.3f * b.asked[i]) b.stuck[i] = std::min(1.2f, b.stuck[i] + dt); else b.stuck[i] = std::max(0.0f, b.stuck[i] - 2 * dt);
			const float k = 1.0f - 0.8f * std::min(1.0f, std::max(0.0f, (b.stuck[i] - 0.4f) / 0.6f)), fat = i <= 0 || (i >= 7 && i <= 10) ? 0.12f : i == 11 || i == 12 ? 0.10f : 0.06f;
			b.asked[i] = 0;
			for (int j = 0; j < n; j++) {
				const V3 d = real[i].p - w[j].foot; if (d.z < -0.15f || d.z > w[j].height + 0.05f) continue;
				const float r = std::sqrt(d.x * d.x + d.y * d.y), R = w[j].radius + fat; if (r >= R) continue;
				// Out by the shortest way, leaning towards the side most of the body is on, so that it does not end up wrapped around a leg.
				V3 o{ c.x - w[j].foot.x, c.y - w[j].foot.y, 0 }; const float ol = len(o); o = ol > 0.02f ? o * (1.0f / ol) : V3{ 1, 0, 0 };
				V3 to = r > 0.01f ? V3{ d.x / r, d.y / r, 0 } + o * 0.8f : o; const float tl = len(to); to = tl > 0.05f ? to * (1.0f / tl) : o;
				const float want = std::max(0.0f, dot(w[j].v, to)) + std::min(d.z < 0.35f ? 0.8f : 1.2f, (R - r) / 0.12f), need = want - dot(real[i].v + dv[i], to);
				in[i] = true; if (want * k > b.asked[i]) { b.asked[i] = want * k; b.askedTo[i] = to; }
				if (need > 0) dv[i] = dv[i] + to * std::min(need, 150.0f * dt * k);
			}
			if (in[i]) { hit++; sum = sum + dv[i]; }
		}
		const V3 rest = hit ? sum * (0.5f / m) : V3{ 0, 0, 0 };                                  // the rest of the body goes along a little, so the joints are not pulled at
		if (hit) { b.shoved++; for (int i = 0; i < 21; i++) { if (!in[i]) dv[i] = rest; if (!has || has[i]) { real[i].v = real[i].v + dv[i]; b.expect[i] = b.expect[i] + dv[i]; } if (sim) b.aside[i] = b.aside[i] + dv[i]; } }
	} else for (int i = 0; i < 21; i++) { b.asked[i] = 0; b.stuck[i] = std::max(0.0f, b.stuck[i] - 2 * dt); }
	if (sim && stepped) for (int i = 0; i < 21; i++) { sim[i].v = sim[i].v + b.aside[i]; b.aside[i] = V3{ 0, 0, 0 }; }
	return hit;
}
