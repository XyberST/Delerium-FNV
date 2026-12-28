#include "face.h"
#include "actor.h"
#include "log.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

// FalloutNV.exe 1.4.0.525. BSFaceGenNiNode +0xAC: BSFaceGenAnimationData (0x1C0 bytes). In it a value block is { vtable, type, time, float* values, count }, 0x14 bytes, one set per layer:
//   speech (and mood) 0x10 / 0x94 / 0xC8, animation 0x24 / 0x38 / 0x4C, what is shown 0x74 / 0xA8 / 0xDC (expressions / modifiers / phonemes); +0x18C "must update", +0x18E "dead".
// On every update the game copies an animation block that holds anything to the shown one and redraws the head. When a dying actor becomes dead it empties all layers and shuts the eyes.
static const uint32_t kAnimVt = 0x1064E1C, kBlockVt = 0x106544C, kNodeVt = 0x10660DC;
static const int kSpeech[3] = { 0x10, 0x94, 0xC8 }, kAnim[3] = { 0x24, 0x38, 0x4C }, kShown[3] = { 0x74, 0xA8, 0xDC }, kCount[3] = { 15, 17, 16 };
enum { E_FEAR = 1, E_SURPRISE = 4, E_NEUTRAL = 5, E_AFRAID = 6, E_PAINED = 13 };
enum { M_BLINK = 0, M_BROWDOWN = 2, M_BROWIN = 4, M_BROWUP = 6, M_LOOKDOWN = 8, M_LOOKUP = 11, M_SQUINT = 12 };      // left; the right one is the next (not for the looks)
enum { P_AAH = 0, P_BIGAAH = 1, P_EEE = 5, P_EH = 6, P_OH = 11 };

static float Clamp(float v) { return v > 0 ? (v < 1 ? v : 1.0f) : 0.0f; }
void FaceTarget(const FaceIn& in, const float seed[8], float closedChance, float strength, FacePose& o) {
	memset(&o, 0, sizeof o); FacePose d; memset(&d, 0, sizeof d);
	// dead: everything slack. The lids stop anywhere between open and shut, the two not quite alike, and the jaw hangs.
	const float lid = seed[0] < closedChance ? 1.0f : seed[0] > 0.9f ? 0.05f : 0.2f + 0.55f * seed[1];
	d.m[M_BLINK] = Clamp(lid + 0.06f * (seed[2] - 0.5f)); d.m[M_BLINK + 1] = Clamp(lid - 0.06f * (seed[2] - 0.5f));
	d.p[P_AAH] = 0.2f + 0.45f * seed[3]; d.p[P_OH] = 0.15f * seed[4]; if (lid < 0.6f) d.m[seed[5] < 0.6f ? M_LOOKUP : M_LOOKDOWN] = 0.35f * seed[6];
	d.m[M_BROWIN] = d.m[M_BROWIN + 1] = 0.15f * seed[7]; d.e[E_PAINED] = 0.12f * seed[5];
	const float a = in.out ? 0.0f : Clamp(in.pain);
	FacePose h; memset(&h, 0, sizeof h);
	if (a > 0) {
		const float t = in.t, wave = 0.5f + 0.5f * std::sin(t * (4.6f + 2.0f * seed[1]) + 6.28f * seed[2]), breath = 0.5f + 0.5f * std::sin(t * (7.0f + 2.5f * seed[3]) + 6.28f * seed[4]);
		const float hit = t < 0.3f ? 1.0f - t / 0.3f : 0.0f, cr = Clamp(in.cramp) * (0.45f + 0.55f * wave), fear = 0.15f + 0.45f * seed[0];
		h.e[E_PAINED] = Clamp(0.75f + 0.25f * cr); h.e[E_FEAR] = fear * (1.0f - cr) * 0.7f; h.e[E_SURPRISE] = 0.35f * hit * seed[6];
		h.m[M_SQUINT] = h.m[M_SQUINT + 1] = Clamp(0.25f + 0.6f * cr + 0.6f * hit); h.m[M_BLINK] = h.m[M_BLINK + 1] = Clamp(0.75f * hit + 0.8f * cr * cr + (wave > 0.93f ? 0.5f : 0.0f));
		h.m[M_BROWIN] = h.m[M_BROWIN + 1] = 0.65f; h.m[M_BROWUP] = h.m[M_BROWUP + 1] = 0.45f * fear * (1.0f - cr); h.m[M_BROWDOWN] = h.m[M_BROWDOWN + 1] = Clamp(0.35f * cr + 0.5f * hit);
		if (in.gape) { h.p[P_BIGAAH] = 0.55f + 0.4f * breath; }
		else { h.p[P_EEE] = Clamp(0.6f * cr + 0.4f * hit); h.p[P_AAH] = (0.15f + 0.4f * breath) * (1.0f - 0.7f * cr); h.p[P_EH] = 0.15f * seed[7]; }
	}
	const float *hv = h.e, *dv = d.e; float* ov = o.e;                                             // the three arrays follow each other
	for (int i = 0; i < 48; i++) ov[i] = Clamp((hv[i] * a + dv[i] * (1.0f - a)) * (i == 15 || i == 16 ? 1.0f : strength));
}
static_assert(sizeof(FacePose) == 48 * sizeof(float), "FacePose is read as one array");

struct Face {
	uint32_t actor = 0, ref = 0, vt = 0, root = 0, node[2] = { 0, 0 }, data[2] = { 0, 0 }; unsigned id = 0; std::string name; float seed[8]; FaceIn in; bool fed = false;
	FacePose cur, sent[2]; bool have[2] = { false, false }, wait[2] = { false, false }, held[2] = { false, false }, dead = false;
	float over = 0, since = 1, waited = 0, firstTaken = -1, age = 0; int writes = 0, taken = 0, wiped = 0;
};
static FaceCfg g_c; static std::vector<Face> g_f;
void FaceSetup(const FaceCfg& c) { g_c = c; if (!(g_c.rate >= 1.0f)) g_c.rate = 1.0f; if (g_c.rate > 60.0f) g_c.rate = 60.0f; g_c.strength = std::max(0.0f, std::min(1.5f, g_c.strength)); g_c.closed = Clamp(g_c.closed); }
int FaceCount() { return (int)g_f.size(); }
void FaceReset() { g_f.clear(); }

struct Seen { uint8_t raw[0x190]; uint32_t at[3][3]; bool dead; };       // one read of the whole thing, and where the values are: [speech, animation, shown][expressions, modifiers, phonemes]
static bool Look(uint32_t data, Seen& s) {
	uint32_t vt = 0; if (!data || (data & 3) || !Rd(data, s.raw, sizeof s.raw)) return false; memcpy(&vt, s.raw, 4); if (vt != kAnimVt) return false;
	const int* sets[3] = { kSpeech, kAnim, kShown };
	for (int l = 0; l < 3; l++) for (int k = 0; k < 3; k++) {
		uint32_t b[5]; memcpy(b, s.raw + sets[l][k], sizeof b); if (b[0] != kBlockVt || b[4] != (uint32_t)kCount[k] || b[3] < 0x10000 || (b[3] & 3)) return false; s.at[l][k] = b[3];
	}
	s.dead = s.raw[0x18E] != 0; return true;
}
static const float* Part(const FacePose& p, int k) { return k == 0 ? p.e : k == 1 ? p.m : p.p; }
static bool Put(const Seen& s, int layer, const FacePose& p) {
	bool ok = true; for (int k = 0; k < 3; k++) {
		float v[17]; const float* f = Part(p, k); memcpy(v, f, kCount[k] * 4); if (layer == 1 && v[k == 0 ? (int)E_NEUTRAL : 0] < 0.002f) v[k == 0 ? (int)E_NEUTRAL : 0] = 0.002f;   // an empty block is not copied, and the old values would stay
		ok = Wr(s.at[layer][k], v, kCount[k] * 4) && ok;
	}
	return ok;
}
static bool Empty(const Seen& s) { FacePose z; memset(&z, 0, sizeof z); bool ok = true; for (int k = 0; k < 3; k++) ok = Wr(s.at[1][k], Part(z, k), kCount[k] * 4) && ok; return ok; }
static bool Took(const Seen& s, const FacePose& p) {                    // is what was asked for what the game shows now?
	for (int k = 0; k < 3; k++) { float v[17]; if (!Rd(s.at[2][k], v, kCount[k] * 4)) return false; const float* f = Part(p, k); for (int i = 0; i < kCount[k]; i++) if (f[i] > 0.01f && std::fabs(v[i] - f[i]) > 0.002f) return false; }
	return true;
}
static uint32_t DataOf(uint32_t node) { uint32_t vt = 0, d = 0; return node && Rd(node, &vt, 4) && vt == kNodeVt && Rd(node + 0xAC, &d, 4) ? d : 0; }
static bool Same(const Face& f, bool& living) {
	uint32_t vt = 0, ref = 0, ls = 0, fl = 0; living = false;
	if (!Rd(f.actor, &vt, 4) || vt != f.vt || !Rd(f.actor + 0xC, &ref, 4) || ref != f.ref || ActorRoot(f.actor) != f.root || (Rd(f.actor + 8, &fl, 4) && (fl & 0x820))) return false;
	if (Rd(f.actor + 0x108, &ls, 4) && ls != 1 && ls != 2) living = true; return true;
}
bool FaceStart(uint32_t actor, unsigned id, const char* name) {
	if (!g_c.on || g_f.size() >= 12) return false; for (const Face& f : g_f) if (f.actor == actor) return true;
	Face f; f.actor = actor; f.id = id; f.name = name; f.root = ActorRoot(actor); if (!f.root || !Rd(actor, &f.vt, 4) || !Rd(actor + 0xC, &f.ref, 4)) return false;
	static int said = 0; auto b = CollectBones(f.root); static const char* nm[2] = { "BSFaceGenNiNodeBiped", "BSFaceGenNiNodeSkinned" }; int n = 0;
	for (int i = 0; i < 2; i++) { auto it = b.find(nm[i]); if (it == b.end()) continue; f.node[i] = it->second; f.data[i] = DataOf(it->second); if (i && f.data[1] == f.data[0]) f.data[1] = 0; Seen s; if (!f.data[i]) continue; if (!Look(f.data[i], s)) { if (said++ < 8) Log("face[%u]: %s: the face data at %08X is not as expected, left alone", id, name, f.data[i]); f.data[i] = 0; continue; } n++; }
	if (!n) { if (said++ < 8) Log("face[%u]: %s: no face to move", id, name); return false; }
	for (float& s : f.seed) s = (float)std::rand() / (float)RAND_MAX;
	memset(&f.cur, 0, sizeof f.cur); memset(f.sent, 0, sizeof f.sent); g_f.push_back(f); return true;
}
void FaceFeed(uint32_t actor, const FaceIn& in) { for (Face& f : g_f) if (f.actor == actor) { f.in = in; f.fed = true; } }
void FaceDrop(uint32_t actor) { for (size_t i = 0; i < g_f.size(); i++) if (g_f[i].actor == actor) { g_f.erase(g_f.begin() + i); return; } }

static bool One(Face& f, float dt) {                                    // false = finished with it
	static int said = 0; bool living = false; if (!Same(f, living)) return false;
	if (living) { for (int d = 0; d < 2; d++) { Seen s; if (f.held[d] && DataOf(f.node[d]) == f.data[d] && Look(f.data[d], s)) Empty(s); } if (said++ < 40) Log("face[%u]: %s is alive again, its face is its own", f.id, f.name.c_str()); return false; }
	f.age += dt; f.over = f.fed ? 0.0f : f.over + dt; if (!f.fed) { f.in.pain = std::max(0.0f, f.in.pain - dt / 0.8f); f.in.cramp = 0; f.in.t += dt; } f.fed = false;
	FacePose want; FaceTarget(f.in, f.seed, g_c.closed, g_c.strength, want);
	const float tau = f.in.out ? 0.08f : f.in.t < 0.3f ? 0.04f : f.in.pain > 0.05f ? 0.12f : 0.6f, k = 1.0f - std::exp(-dt / tau); float left = 0;
	float *c = f.cur.e; const float* w = want.e; for (int i = 0; i < 48; i++) { c[i] += (w[i] - c[i]) * k; left = std::max(left, std::fabs(w[i] - c[i])); }
	f.since += dt; const bool due = f.since >= 1.0f / g_c.rate; bool settled = f.over > 1.5f && left < 0.01f, any = false; if (due) f.since = 0;
	for (int d = 0; d < 2; d++) {
		if (!f.data[d]) continue; Seen s; if (DataOf(f.node[d]) != f.data[d] || !Look(f.data[d], s)) { f.data[d] = 0; continue; } any = true;
		if (s.dead && !f.dead) { f.dead = true; f.wiped++; f.have[d] = false; }                       // the game has just emptied every layer and shut the eyes: ours again
		if (f.wait[d] && Took(s, f.sent[d])) { f.wait[d] = false; f.taken++; f.waited = 0; if (f.firstTaken < 0) f.firstTaken = f.age; if (s.dead) { Empty(s); f.held[d] = false; } }      // drawn. While it is only dying the game keeps blinking and moving its lips, so ours stays on top till it is dead
		float diff = f.have[d] ? 0.0f : 1.0f; if (f.have[d]) for (int i = 0; i < 48; i++) diff = std::max(diff, std::fabs(f.sent[d].e[i] - c[i]));
		if ((due && diff > (settled ? 0.004f : 0.015f)) || !f.have[d]) {
			const uint8_t one = 1; if (Put(s, 1, f.cur) && Wr(f.data[d] + 0x18C, &one, 1)) { f.sent[d] = f.cur; f.have[d] = f.wait[d] = f.held[d] = true; f.writes++; settled = false; }
		} else if (f.wait[d]) { settled = false; f.waited += dt; }
	}
	if (!any) { if (said++ < 40) Log("face[%u]: %s: the game replaced the face, left alone", f.id, f.name.c_str()); return false; }
	const bool late = f.over > (f.wait[0] || f.wait[1] ? 120.0f : 30.0f); if (!(settled && f.dead) && !late) return true;
	uint8_t nb[0x44] = {}; uint32_t nf = 0; bool must = false;
	for (int d = 0; d < 2; d++) { Seen s; if (!f.data[d] || !Look(f.data[d], s)) continue; must = s.raw[0x18C] != 0; if (f.have[d] && s.dead) Put(s, 0, f.sent[d]); Empty(s); Rd(f.node[d] + 0xAC, nb, sizeof nb); Rd(f.node[d] + 0x30, &nf, 4); }   // the speech layer gets the same, so nothing brings the shut eyes back.
	if (said++ < 60) Log("face[%u]: %s: %s%s, lids %.2f, jaw %.2f; %d faces sent, %d drawn, the first after %.2f s, emptied by the game %d times%s", f.id, f.name.c_str(), f.in.out ? "slack at once" : "pain, then slack", late ? " (gave up waiting)" : "", f.cur.m[0], f.cur.p[0], f.writes, f.taken, f.firstTaken, f.wiped, f.dead ? "" : ", never marked dead");
	if (!f.taken) { static int bad = 0; if (bad++ < 12) Log("face[%u]: the game never drew it: must-update still %d, animation update %d, node flags %08X", f.id, (int)must, (int)nb[0x2A], nf); }
	return false;
}
void FaceTick(float dt) { for (size_t i = 0; i < g_f.size();) if (One(g_f[i], dt)) i++; else g_f.erase(g_f.begin() + i); }
