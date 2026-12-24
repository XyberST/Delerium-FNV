// g++ -std=c++17 -Isrc tools/weapon_test.cpp -o weapon_test && ./weapon_test        (the numbers are examples, not read from the game)
#include "weapon.h"
#include <cstdio>
#include <cmath>
int bad = 0; void Is(const char* n, float got, float lo, float hi) { const bool ok = got >= lo && got <= hi; if (!ok) bad++; printf("%s %-44s %.2f (%.2f..%.2f)\n", ok ? "ok  " : "FAIL", n, got, lo, hi); }
int main() {
	auto P = [](int t, int d, int n, int landed, float m, float r = 1.0f) { return PowerOnBody(WeaponPower({ t, d, n, landed, m }, 50, 10), r); };
	Is("shotgun, 3 m, one hit seen", P(5, 60, 7, 1, 3), 1, 1.6f); Is("shotgun, 10 m", P(5, 60, 7, 1, 10), 1, 1); Is("shotgun, 30 m, one pellet", P(5, 60, 7, 1, 30), 0, .59f);
	Is("shotgun, 30 m, five pellets", P(5, 60, 7, 5, 30), 1, 1.6f); Is("sawed-off (pistol type), 2 m", P(3, 60, 7, 2, 2), 1, 1.6f); Is("shotgun, range unknown", P(5, 60, 7, 1, -1), 1, 1);
	Is("projectiles unknown, 4 hits at once, 40 m", P(5, 10, 1, 4, 40), 1, 1.6f); Is("light pistol", P(3, 16, 1, 1, 5), 0, .59f); Is("light rifle", P(5, 18, 1, 1, 5), 0, .59f);
	Is("big rifle", P(5, 60, 1, 1, 80), 1, 1.6f); Is("anti-materiel", P(5, 110, 1, 1, 80), 1.6f, 2.5f); Is("minigun, 3 hits in one slow frame", P(8, 10, 1, 3, 5), 0, .59f); Is("automatic, 3 hits in one slow frame", P(6, 12, 1, 3, 5), 0, .59f);
	Is("laser rifle", P(7, 22, 1, 1, 5), 0, .59f); Is("three-beam laser", P(7, 60, 3, 3, 3), 0, .99f); Is("shotgun on a super mutant, 3 m", P(5, 60, 7, 7, 3, 1.4f), .5f, .99f); Is("anti-materiel on a super mutant", P(5, 110, 1, 1, 50, 1.4f), 1, 2);
	Is("fists", P(0, 90, 0, 1, 1), -1, -1); Is("melee on a mutant", P(2, 90, 0, 1, 1, 1.4f), -1, -1); Is("launcher", P(9, 120, 1, 1, 20), -1, -1); Is("no weapon", P(-1, 0, 0, 0, -1), -1, -1);
	printf("%d failed\n", bad); return bad != 0;
}
