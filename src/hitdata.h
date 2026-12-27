// The game's record of a hit, ActorHitData (0x64 bytes; layout from JIP LN NVSE's GameProcess.h). Only reads memory, through Rd(), so tools/weapon_test.cpp can run it on a made-up image.
#pragma once
#include <algorithm>
#include "actor.h"
#include <cmath>
#include <cstring>
struct HitData {
	uint32_t attacker = 0, flags = 0, weapon = 0, weaponId = 0; int skill = -1, location = -1, type = -1, baseDamage = 0, projectiles = 0; float damage = 0, at[3] = { 0, 0, 0 };   // weapon: the form, 0 = none; type: its weapon type
	bool explosion() const { return (flags & 0x2000) != 0; }
};
// A weapon form: type byte 0x28 at +4, FormID +0xC, base damage +0xA0, weapon type +0xF4, projectiles +0x11E.
inline bool ReadWeapon(uint32_t w, HitData& h) {
	uint8_t form = 0, type = 0, n = 0; uint16_t dmg = 0; uint32_t id = 0;
	if (w < 0x10000 || (w & 3) || !Rd(w + 4, &form, 1) || form != 0x28 || !Rd(w + 0xC, &id, 4) || !Rd(w + 0xA0, &dmg, 2) || !Rd(w + 0xF4, &type, 1) || type > 13 || !Rd(w + 0x11E, &n, 1)) return false;
	h.weapon = w; h.weaponId = id; h.type = type; h.baseDamage = dmg; h.projectiles = n; return true;
}
// +0 attacker, +4 target, +8 projectile, +0xC the weapon's skill (an actor value: Guns is 41), +0x10 hit location (-1 none), +0x14 damage, +0x30 weapon, +0x38 where it struck, +0x58 flags. attacker 0 = any.
inline bool ReadHitData(uint32_t p, uint32_t target, uint32_t attacker, HitData& out) {
	uint32_t h[0x18]; if (p < 0x10000 || (p & 3) || !Rd(p, h, sizeof h)) return false;
	const int skill = (int)h[3], loc = (int)h[4]; float dmg; memcpy(&dmg, &h[5], 4);
	if (h[1] != target || (attacker && h[0] && h[0] != attacker) || skill < -1 || skill > 76 || loc < -1 || loc > 14 || !std::isfinite(dmg) || std::fabs(dmg) > 1e6f) return false;
	HitData r; r.attacker = h[0]; r.skill = skill; r.location = loc; r.damage = dmg; r.flags = h[22]; memcpy(r.at, &h[14], 12);
	if (h[12] && !ReadWeapon(h[12], r)) return false;
	out = r; return true;
}
inline uint32_t ActorProcess(uint32_t actor) {                    // only the two nearest detail levels have the fields below
	uint32_t p = 0, level = 9; return actor > 0x10000 && Rd(actor + 0x68, &p, 4) && p > 0x10000 && Rd(p + 0x28, &level, 4) && level <= 1 ? p : 0;
}
inline bool LastHitData(uint32_t target, HitData& out) {          // the process's own copy of the last hit
	const uint32_t p = ActorProcess(target); uint32_t h = 0; return p && Rd(p + 0x240, &h, 4) && ReadHitData(h, target, 0, out);
}
inline bool HeldWeapon(uint32_t actor, HitData& out) {            // what an actor has in its hands
	const uint32_t p = ActorProcess(actor); uint32_t e = 0, w = 0; return p && Rd(p + 0x114, &e, 4) && e > 0x10000 && Rd(e + 8, &w, 4) && ReadWeapon(w, out);
}
// The game's hit location as a rig part: -1 not known. at: where it struck and p: the parts, both in the same frame and unit (at may be null). Torso hits go to the nearest of the pelvis and the spine.
inline int PartOfLocation(int loc, const float* at, const float (*p)[3]) {
	static const int part[15] = { 9, 12, 12, 14, 15, 18, 19, 1, 2, 3, 4, 5, 6, 12, -1 };     // torso, head (two), left arm, right arm, left leg, right leg, brain, weapon
	if (loc < 0 || loc > 14) return -1;
	if (loc == 0 && at && p) { static const int trunk[5] = { 0, 7, 8, 9, 10 }; int best = 9; float bd = 0.5f; for (int i : trunk) { const float x = at[0] - p[i][0], y = at[1] - p[i][1], z = at[2] - p[i][2], d = std::sqrt(x * x + y * y + z * z); if (d < bd) { bd = d; best = i; } } return best; }
	return part[loc];
}
// The rig part a shot along o + t * d (d of length 1, same frame as the parts) goes into: the first one it meets, else the nearest if it passes within 'miss' metres, else -1.
inline int PartOnRay(const float* o, const float* d, const float (*p)[3], float miss = 0.15f) {
	static const int par[21] = { -1, 0, 1, 2, 0, 4, 5, 0, 7, 8, 9, 10, 11, 10, 13, 14, 15, 10, 17, 18, 19 };
	static const float rad[21] = { 0.15f, 0.09f, 0.07f, 0.06f, 0.09f, 0.07f, 0.06f, 0.15f, 0.15f, 0.16f, 0.17f, 0.07f, 0.12f, 0.08f, 0.06f, 0.05f, 0.05f, 0.08f, 0.06f, 0.05f, 0.05f };
	int in = -1, near_ = -1; float first = 1e9f, mid = 1e9f, gap = miss;
	for (int pass = 0; pass < 2; pass++) for (int i = 0; i < 21; i++) for (int k = 0; k < 3; k++) {                                   // the part's middle, and a quarter of the way to its parent on both sides of the joint
		int own = i; float q[3]; if (k && par[i] < 0) break;
		for (int c = 0; c < 3; c++) q[c] = k == 0 ? p[i][c] : p[i][c] + (p[par[i]][c] - p[i][c]) * (k == 1 ? 0.25f : 0.75f);
		if (k == 2) own = par[i];
		const float r[3] = { q[0] - o[0], q[1] - o[1], q[2] - o[2] }, t = r[0] * d[0] + r[1] * d[1] + r[2] * d[2]; if (t < 0) continue;
		const float x = r[0] - d[0] * t, y = r[1] - d[1] * t, z = r[2] - d[2] * t, off = std::sqrt(x * x + y * y + z * z), g = off - rad[own];
		if (g < 0) { if (!pass) first = std::min(first, t); else if (t < first + 0.12f && off < mid) { mid = off; in = own; } }      // of those it meets first, the one it goes most squarely through
		if (g < gap) { gap = g; near_ = own; }
	}
	return in >= 0 ? in : near_;
}
