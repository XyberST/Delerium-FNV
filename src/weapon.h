// How hard the killing weapon hits a body: 1 and up takes it off its feet. Plain maths, no game calls, so tools/weapon_test.cpp can run it.
#pragma once
#include <algorithm>
struct WeaponHit {                                    // the weapon of a hit, read from the game's TESObjectWEAP (damage +0xA0, type +0xF4, projectiles +0x11E)
	int type = -1, damage = 0, projectiles = 0;       // type: 3 pistol, 4 energy pistol, 5 rifle, 6 automatic, 7 energy rifle, 8 minigun / flamer
	int landed = 0;                                   // hits by it at the same moment
	float metres = -1;                                // from the shooter, -1 = not known
};
// -1: not a gun, or the weapon is not known (the caller then goes by the kick). heavyDamage: base damage of a single-bullet gun that counts as big. shotgunRange (m): how far a shotgun is sure to.
inline float WeaponPower(const WeaponHit& h, float heavyDamage, float shotgunRange) {
	if (h.type < 3 || h.type > 8) return -1.0f;
	const bool energy = h.type == 4 || h.type == 7;
	if (!energy && (h.projectiles >= 3 || (h.landed >= 3 && (h.type == 3 || h.type == 5)))) {      // a shotgun: by range, or by how much of the shot landed
		const int n = h.projectiles >= 3 ? h.projectiles : std::max(7, h.landed);
		const float close = h.metres < 0 ? 1.0f : shotgunRange > 0 ? 1.6f - 0.6f * h.metres / shotgunRange : 0.0f;
		return std::max(0.0f, std::min(1.6f, std::max(close, 2.0f * h.landed / n)));
	}
	if (heavyDamage <= 0) return 0.0f;
	return std::min(2.5f, h.damage / heavyDamage * (energy ? 0.5f : 1.0f));                        // light and plasma carry little push
}
inline float PowerOnBody(float power, float legRatio) { return power > 0 && legRatio > 1.2f ? power / (legRatio * legRatio) : power; }   // a super mutant is harder to move
