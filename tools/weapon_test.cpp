// g++ -std=c++17 -Isrc tools/weapon_test.cpp -o weapon_test && ./weapon_test        (the numbers are examples, not read from the game)
#include "weapon.h"
#include "hitdata.h"
#include <cstdio>
#include <cmath>
static const uint32_t B = 0x100000; static uint8_t M[0x4000]; bool Rd(uint32_t a, void* o, size_t n) { if (a < B || a + n > B + sizeof M) return false; memcpy(o, M + a - B, n); return true; }
template <class T> void W(uint32_t a, T v) { memcpy(M + a - B, &v, sizeof v); }
int bad = 0; void Is(const char* n, float got, float lo, float hi) { const bool ok = got >= lo && got <= hi; if (!ok) bad++; printf("%s %-44s %.2f (%.2f..%.2f)\n", ok ? "ok  " : "FAIL", n, got, lo, hi); }
int main() {
	auto P = [](int t, int d, int n, int landed, float m, float r = 1.0f) { return PowerOnBody(WeaponPower({ t, d, n, landed, m }, 50, 10), r); };
	Is("shotgun, 3 m, one hit seen", P(5, 60, 7, 1, 3), 1, 1.6f); Is("shotgun, 10 m", P(5, 60, 7, 1, 10), 1, 1); Is("shotgun, 30 m, one pellet", P(5, 60, 7, 1, 30), 0, .59f);
	Is("shotgun, 30 m, five pellets", P(5, 60, 7, 5, 30), 1, 1.6f); Is("sawed-off (pistol type), 2 m", P(3, 60, 7, 2, 2), 1, 1.6f); Is("shotgun, range unknown", P(5, 60, 7, 1, -1), 1, 1);
	Is("projectiles unknown, 4 hits at once, 40 m", P(5, 10, 1, 4, 40), 1, 1.6f); Is("light pistol", P(3, 16, 1, 1, 5), 0, .59f); Is("light rifle", P(5, 18, 1, 1, 5), 0, .59f);
	Is("big rifle", P(5, 60, 1, 1, 80), 1, 1.6f); Is("anti-materiel", P(5, 110, 1, 1, 80), 1.6f, 2.5f); Is("minigun, 3 hits in one slow frame", P(8, 10, 1, 3, 5), 0, .59f); Is("automatic, 3 hits in one slow frame", P(6, 12, 1, 3, 5), 0, .59f);
	Is("laser rifle", P(7, 22, 1, 1, 5), 0, .59f); Is("three-beam laser", P(7, 60, 3, 3, 3), 0, .99f); Is("shotgun on a super mutant, 3 m", P(5, 60, 7, 7, 3, 1.4f), .5f, .99f); Is("anti-materiel on a super mutant", P(5, 110, 1, 1, 50, 1.4f), 1, 2);
	Is("fists", P(0, 90, 0, 1, 1), -1, -1); Is("melee on a mutant", P(2, 90, 0, 1, 1, 1.4f), -1, -1); Is("launcher", P(9, 120, 1, 1, 20), -1, -1); Is("no weapon", P(-1, 0, 0, 0, -1), -1, -1);
	const uint32_t npc = B + 0x100, me = B + 0x400, gun = B + 0x800, hit = B + 0x1000, proc = B + 0x1100, mine = B + 0x1500, entry = B + 0x1A00;
	W(gun + 4, (uint8_t)0x28); W(gun + 0xC, 0x8ED0Bu); W(gun + 0xA0, (uint16_t)60); W(gun + 0xF4, (uint8_t)5); W(gun + 0x11E, (uint8_t)7);
	W(hit, me); W(hit + 4, npc); W(hit + 0xC, 41); W(hit + 0x10, 3); W(hit + 0x14, 55.0f); W(hit + 0x30, gun); W(hit + 0x58, 0x10u); W(npc + 0x68, proc); W(proc + 0x240, hit); W(me + 0x68, mine); W(mine + 0x114, entry); W(entry + 8, gun);
	HitData h; Is("a hit with the Guns skill (41) is read", ReadHitData(hit, npc, me, h) && h.type == 5 && h.baseDamage == 60 && h.projectiles == 7 && h.weaponId == 0x8ED0B && h.location == 3 && h.flags == 0x10, 1, 1);
	Is("a hit on somebody else is not", ReadHitData(hit, me, 0, h), 0, 0); Is("the process's last hit", LastHitData(npc, h) && h.weapon == gun, 1, 1); Is("the gun in the shooter's hands", HeldWeapon(me, h) && h.projectiles == 7, 1, 1);
	W(hit + 0xC, 45); W(hit + 0x10, -1); Is("no location, unarmed skill", ReadHitData(hit, npc, me, h), 1, 1); W(gun + 4, (uint8_t)0x18); Is("not a weapon form", ReadHitData(hit, npc, me, h), 0, 0); W(proc + 0x28, 3u); Is("a far actor's process is left alone", LastHitData(npc, h), 0, 0);
	{ float pp[21][3] = {}; for (int i = 0; i < 21; i++) pp[i][2] = i == 0 ? 1.0f : i >= 7 && i <= 10 ? 1.0f + 0.12f * (i - 6) : 0.0f; const float low[3] = { 0, 0, 1.02f }, high[3] = { 0, 0, 1.5f }, far_[3] = { 50, 0, 0 };
	Is("torso hit low: pelvis", PartOfLocation(0, low, pp), 0, 0); Is("torso hit high: chest", PartOfLocation(0, high, pp), 10, 10); Is("torso, no usable point", PartOfLocation(0, far_, pp), 9, 9); Is("right leg", PartOfLocation(11, nullptr, nullptr), 5, 5); Is("weapon hit: not known", PartOfLocation(14, nullptr, nullptr), -1, -1); Is("none", PartOfLocation(-1, nullptr, nullptr), -1, -1); }
	{ const float pp[21][3] = { {0,0,1.0f},{0,.1f,.75f},{0,.1f,.35f},{.05f,.1f,.05f},{0,-.1f,.75f},{0,-.1f,.35f},{.05f,-.1f,.05f},{0,0,1.1f},{0,0,1.2f},{0,0,1.3f},{0,0,1.4f},{0,0,1.55f},{0,0,1.7f},{0,.1f,1.45f},{0,.25f,1.3f},{0,.27f,1.05f},{0,.28f,.85f},{0,-.1f,1.45f},{0,-.25f,1.3f},{0,-.27f,1.05f},{0,-.28f,.85f} };
	const float d[3] = { -1, 0, 0 }; struct { const char* n; float y, z; int lo, hi; } c[] = { {"aim at the chest",0,1.4f,10,10},{"aim at the belly",0,1.13f,0,8},{"aim at the head",0,1.72f,12,12},{"aim at a shin",.1f,.35f,2,2},{"aim at a forearm",-.27f,1.05f,19,19},{"aim well past it",1.5f,1.2f,-1,-1} };
	for (auto& k : c) { const float o[3] = { 5, k.y, k.z }; Is(k.n, PartOnRay(o, d, pp), k.lo, k.hi); }
	const float o[3] = { -5, 0, 1.4f }; Is("aim away from it", PartOnRay(o, d, pp), -1, -1); }
	printf("%d failed\n", bad); return bad != 0;
}
