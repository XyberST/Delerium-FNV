// Offline test of the bone search and of cut-off bones (src/actor.cpp) on a small made-up skeleton. Not part of the plugin.
// g++ -std=c++17 -Isrc -Itools/stub tools/bones_test.cpp src/actor.cpp -o bones_test && ./bones_test
#include "actor.h"
#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstring>
static std::vector<uint8_t> g_mem(1 << 20); static const uint32_t kBase = 0x20000000; static uint32_t g_top = 0x100; static int g_failed;
int ReadProcessMemory(HANDLE, LPCVOID a, void* o, SIZE_T n, SIZE_T* got) { const uint64_t p = (uint64_t)(uintptr_t)a; if (p < kBase || p + n > kBase + g_mem.size()) return 0; memcpy(o, &g_mem[p - kBase], n); *got = n; return 1; }
int WriteProcessMemory(HANDLE, void*, const void*, SIZE_T, SIZE_T*) { return 0; }
template <class T> static void W(uint32_t a, T v) { memcpy(&g_mem[a - kBase], &v, sizeof v); }
static uint32_t Al(uint32_t n) { const uint32_t p = g_top; g_top += (n + 15) & ~15u; return kBase + p; }
static uint32_t Node(const char* name, uint32_t parent, float x, float wx, float scale, float wscale) {
	const uint32_t n = Al(0xB0), s = Al(64), kids = Al(64); strcpy((char*)&g_mem[s - kBase], name); W(n, 0x109B5ACu); W(n + 8, s); W(n + 0x18, parent); W(n + 0xA0, kids);
	for (int i = 0; i < 3; i++) { W(n + 0x34 + i * 16, 1.0f); W(n + 0x68 + i * 16, 1.0f); }
	W(n + 0x58, x); W(n + 0x64, scale); W(n + 0x8C, wx); W(n + 0x98, wscale);
	if (parent) { uint16_t e; uint32_t k; memcpy(&e, &g_mem[parent + 0xA6 - kBase], 2); memcpy(&k, &g_mem[parent + 0xA0 - kBase], 4); W(k + 4u * e, n); W(parent + 0xA6, (uint16_t)(e + 1)); }
	return n;
}
static void Check(bool ok, const char* what) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); g_failed += !ok; }
int main() {
	const uint32_t root = Node("Scene Root", 0, 0, 0, 1, 1), cut = Node("DismemberedLimb1 Head1", root, 0, 0, 1, 1), neckC = Node("Bip01 Neck1", cut, 90, 90, 1, 1); Node("Bip01 Head", neckC, 5, 95, 1, 1);
	const uint32_t spine = Node("Bip01 Spine2", root, 10, 10, 1, 1), neck = Node("Bip01 Neck1", spine, 5, 15, 0.0f, 0.0f), head = Node("Bip01 Head", neck, 5, 15, 1, 0.0f);
	auto b = CollectBones(root); Check(b["Bip01 Neck1"] == neck && b["Bip01 Head"] == head, "the corpse's own neck and head are found, not the severed copies"); Check(b["Bip01 Spine2"] == spine && !b.count("DismemberedLimb1 Head1"), "the rest of the skeleton is still found");
	auto c = CollectBones(cut); Check(c.count("Bip01 Head") == 1, "searching from the severed limb itself still works");
	WorldXform w; Check(NodeWorldUnhidden(head, w) && std::fabs(w.T[0] - 20) < 1e-4f && w.S == 1.0f, "a cut-off head gets the place it would have at normal size"); Check(NodeWorldUnhidden(spine, w) && w.T[0] == 10, "a normal bone is read as it is");
	printf("%d failed\n", g_failed); return g_failed != 0;
}
