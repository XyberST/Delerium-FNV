// Offline test of the ray cast guard (src/pick.cpp): wrong objects must never reach the game's PickObject. 32-bit, not part of the plugin.
// zig c++ -target x86-linux-musl -std=c++17 -Isrc -Itools/stub -fno-sanitize=undefined tools/pick_test.cpp src/pick.cpp -o pick_test && ./pick_test
#include "pick.h"
#include <sys/mman.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
static int g_failed, g_calls;
static bool Ok(uint32_t a, size_t n) { return (a >= 0xC69000 && a + n <= 0xC6A000) || (a >= 0x1040000 && a + n <= 0x1270000) || (a >= 0x20000000 && a + n <= 0x20010000) || (a >= 0x11C0000 && a + n <= 0x1270000); }
bool Rd(uint32_t a, void* o, size_t n) { if (!Ok(a, n)) return false; memcpy(o, (void*)(uintptr_t)a, n); return true; }
bool Wr(uint32_t a, const void* in, size_t n) { if (!Ok(a, n)) return false; memcpy((void*)(uintptr_t)a, in, n); return true; }
void Log(const char*, ...) {}
extern "C" __attribute__((thiscall)) bool FakePick(void* world, void* blk) {          // like the game: calls the object's slot 37 first
	uint32_t vt = *(uint32_t*)world; g_calls++; if (*(uint32_t*)(vt + 0x94) == 0x00EC60FA) { printf("FAIL pure virtual call: the game would have aborted\n"); exit(1); }
	*(float*)((char*)blk + 0x40) = 0.5f; return true; }
static void W(uint32_t a, uint32_t v) { *(uint32_t*)(uintptr_t)a = v; }
static void Check(bool ok, const char* w) { printf("%s %s\n", ok ? "ok  " : "FAIL", w); g_failed += !ok; }
int main() {
	auto map = [](uint32_t a, size_t n) { if (mmap((void*)(uintptr_t)a, n, 7, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) == MAP_FAILED) { perror("mmap"); exit(2); } };
	map(0xC69000, 0x1000); map(0x1040000, 0x230000); map(0x20000000, 0x10000);
	const uint8_t stub[] = { 0x55, 0x8B, 0xEC, 0x5D, 0xB8 }; memcpy((void*)0xC696D0, stub, 5); *(uint32_t*)0xC696D5 = (uint32_t)(uintptr_t)&FakePick; *(uint16_t*)0xC696D9 = 0xE0FF;
	W(0x10C69F4 + 200, 0xC696D0); W(0x10C69F4 + 0x94, 0xD47A30); W(0x104D8E8 + 0x94, 0xEC60FA);
	const uint32_t hk = 0x20000100, world = 0x20000200, listener = 0x20000300, actor = 0x20000400, cell = 0x20000600, co = 0x20001000, body = 0x20001100, hb = 0x20001200;
	W(world, 0x10C69F4); W(world + 8, hk); W(listener, 0x104D8E8); W(listener + 8, hk);       // the object in the crash log, with the hkpWorld at +8 as the old search accepted
	W(actor + 0x40, cell); W(co + 0x10, body); W(body + 8, hb); W(hb + 8, hk);
	W(cell + 0x10, listener);
	float a[3] = { 0, 0, 10 }, b[3] = {}, n[3], f; bool hit; char how[200];
	PickSetWorld(listener); Check(!PickCast(a, b, 1, hit, f, n) && g_calls == 0, "the crash log's object is refused before the game is called");
	Check(PickFindWorld(actor, co, how, sizeof how) == 0, "the world search does not settle on it either");
	W(0x11CA0D8, world); Check(PickFindWorld(actor, co, how, sizeof how) == world, "the game's own world pointer is found");
	PickSetWorld(world); Check(PickCast(a, b, 1, hit, f, n) && hit && f == 0.5f && g_calls == 1, "a real world is still cast in");
	W(world, 0x104D8E8); Check(!PickCast(a, b, 1, hit, f, n) && g_calls == 1, "a world freed and reused is refused");
	printf("%d failed\n", g_failed); return g_failed != 0;
}
