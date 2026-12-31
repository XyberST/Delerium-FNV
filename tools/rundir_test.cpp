// g++ -std=c++17 -Isrc tools/rundir_test.cpp -o rundir && ./rundir
#include "rundir.h"
#include <cmath>
#include <cstdio>
static int bad = 0;
static void Is(const char* n, float a, float b) { const bool ok = std::fabs(a - b) < 0.01f; if (!ok) bad++; printf("%-52s %6.2f %s\n", n, a, ok ? "ok" : "WRONG"); }
// what observe.cpp did before: only the running speed the ragdoll had lost was put back
static float Old(float run, float now) { return now + std::min(run, std::max(0.0f, run - now)); }
int main() {
	Is("charging at 5, ragdoll kept 4", RunIntoShot(5, 4, -1).along, 1.5f);
	Is("charging at 5: too slow to trip", RunIntoShot(5, 4, -1).left, 1.5f);
	Is("charging at 5, kicked back at 2", RunIntoShot(5, -2, -1).along, -0.5f);
	Is("fleeing at 5, ragdoll has 7", RunIntoShot(5, 7, 1).along, 5.6f);
	Is("fleeing at 5, ragdoll kept 2", RunIntoShot(5, 2, 1).along, 5.0f);
	Is("fleeing at 5 still trips", RunIntoShot(5, 2, 1).left, 5.0f);
	int moved = 0, faster = 0, jump = 0;
	for (float run = 0; run < 8; run += 0.25f) for (float now = -6; now < 10; now += 0.25f) {
		for (float c = -0.3f; c <= 0.3f; c += 0.05f) if (std::fabs(RunIntoShot(run, now, c).along - Old(run, now)) > 0.001f) moved++;     // from the side: exactly as before
		for (float c = -1; c <= 1; c += 0.01f) { const RunShot r = RunIntoShot(run, now, c), q = RunIntoShot(run, now, c + 0.01f);
			if (std::fabs(r.along) > std::max(std::fabs(Old(run, now)), std::fabs(now)) + 0.001f) faster++;                                    // never thrown faster than before or than the game did
			if (std::fabs(r.along - q.along) > 0.25f || r.left > run + 0.001f) jump++; }
	}
	Is("from the side: changed cases", (float)moved, 0); Is("thrown faster than before", (float)faster, 0); Is("jumps between angles", (float)jump, 0);
	printf("%d failed\n", bad); return bad != 0;
}
