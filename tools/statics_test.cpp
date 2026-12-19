// Helper of statics_check.py: runs GatherStatics on a memory image and prints the triangles (Havok units, world frame).
// g++ -std=c++17 -O1 -Isrc tools/statics_test.cpp src/statics.cpp -o statics_test
#include "actor.h"
#include "statics.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
static std::vector<uint8_t> g_mem; static uint32_t g_base; static float g_k;
bool Rd(uint32_t a, void* o, size_t n) { if (a == 0x12682C8 && n == 4) { memcpy(o, &g_k, 4); return true; } if (a < g_base || (uint64_t)a + n > (uint64_t)g_base + g_mem.size()) return false; memcpy(o, &g_mem[a - g_base], n); return true; }
int main(int __argc_, char** v) {
	FILE* f = fopen(v[1], "rb"); fseek(f, 0, SEEK_END); g_mem.resize(ftell(f)); rewind(f); if (fread(g_mem.data(), 1, g_mem.size(), f) != g_mem.size()) return 2; fclose(f);
	g_base = strtoul(v[2], 0, 16); const uint32_t hk = strtoul(v[3], 0, 16), isl = strtoul(v[5], 0, 16); const int i = atoi(v[4]); g_k = (float)atof(v[6]);
	uint32_t e; Rd(isl + 0x48, &e, 4); e += 4 * i; const uint32_t one = 1; memcpy(&g_mem[isl + 0x48 - g_base], &e, 4); memcpy(&g_mem[isl + 0x4C - g_base], &one, 4);
	WorldXform r{ { 1, 0, 0, 0, 1, 0, 0, 0, 1 }, { 0, 0, 0 }, 1 }; float c[3] = { 0, 0, 0 }, rad = 1000; if (__argc_ > 10) { for (int q = 0; q < 3; q++) c[q] = (float)atof(v[7 + q]); rad = (float)atof(v[10]); } StaticTris t; StaticStats s;
	if (!GatherStatics(hk, r, 1.0f / 7, c, rad, rad, rad, 100000, t, s)) { fprintf(stderr, "world refused"); return 1; }
	for (size_t k = 0; k < t.tri.size(); k += 3) { for (int j = 0; j < 3; j++) for (int q = 0; q < 3; q++) printf("%.5f ", t.pos[t.tri[k + j] * 3 + q]); puts(""); }
	if (s.bad || !s.unknown.empty()) fprintf(stderr, "bad %d unknown%s", s.bad, s.unknown.c_str());
}
