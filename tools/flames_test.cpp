// Offline test of src/flames.cpp on a made-up list of effects. Not part of the plugin.
// g++ -std=c++17 -Isrc tools/flames_test.cpp src/flames.cpp -o flames_test && ./flames_test
#include "flames.h"
#include "actor.h"
#include <cstdio>
#include <cstring>
static const uint32_t B = 0x20000000, L = 0x011E0E80 + 0x60; static uint8_t M[0x8000]; static uint32_t top = 16, g_list[2]; static int bad;
bool Rd(uint32_t a, void* o, size_t n) { if (a >= L && a + n <= L + 8) { memcpy(o, (uint8_t*)g_list + (a - L), n); return true; } if (a < B || a + n > B + sizeof M) return false; memcpy(o, M + (a - B), n); return true; }
static void W(uint32_t a, uint32_t v) { memcpy(M + (a - B), &v, 4); }
static uint32_t Al(uint32_t n) { const uint32_t p = B + top; top += (n + 15) & ~15u; return p; }
static uint32_t Str(const char* s) { const uint32_t p = Al(strlen(s) + 1); memcpy(M + (p - B), s, strlen(s) + 1); return p; }
static uint32_t Fx(uint32_t vt, uint32_t on, const char* fill, const char* part, int resist, const char* model = nullptr, uint8_t flags = 0) {
	const uint32_t e = Al(0x6C), sh = Al(0x170), ae = Al(0x48), it = Al(0x24), st = Al(0xAC);
	W(e, vt); W(e + 0x18, ae); W(e + 0x1C, on); W(e + 0x24, flags); if (vt == 0x0107B70C) W(e + 0x30, sh); W(sh + 0xC, 0x1234); if (fill) W(sh + 0x150, Str(fill)); if (part) W(sh + 0x15C, Str(part));
	W(ae + 0xC, it); W(it + 0x14, st); W(st + 4, 0x10); W(st + 0x68, (uint32_t)resist); if (model) W(st + 0x1C, Str(model)); return e;
}
static void List(std::initializer_list<uint32_t> es) { g_list[0] = g_list[1] = 0; uint32_t* c = g_list; uint32_t prev = 0; for (uint32_t e : es) { if (c == g_list && !g_list[0]) { g_list[0] = e; } else { const uint32_t n = Al(8); W(n, e); W(n + 4, 0); if (prev) W(prev + 4, n); else g_list[1] = n; prev = n; } } }
static void Is(bool ok, const char* w) { printf("%s %s\n", ok ? "ok  " : "FAIL", w); bad += !ok; }
int main() {
	const uint32_t A = 0x30000000, O = 0x30001000, S = 0x0107B70C, H = 0x0107B24C;
	List({}); Is(!LookForFlames(A).burning && !FlamesProven(), "empty list: nothing, and nothing proven");
	List({ Fx(0x1069C5C, A, nullptr, "effects\\fire.dds", 0) }); Is(!LookForFlames(A).burning && !FlamesProven(), "another kind of effect is not looked at");
	const uint32_t acid = Fx(S, A, "Effects\\GreenGoo.dds", nullptr, 54), fire = Fx(S, A, nullptr, "Textures\\Effects\\FXFireAtlas.dds", -1), other = Fx(S, O, nullptr, "effects\\flames.dds", 0x34);
	List({ acid, other }); FlameLook r = LookForFlames(A); Is(!r.burning && r.effects == 1 && FlamesProven(), "poison on it, fire on somebody else"); printf("     %s\n", r.why); Is(LookForFlames(O).burning, "the somebody else burns");
	List({ other, acid, fire }); r = LookForFlames(A); Is(r.burning && r.shader == 0x1234, "known by its texture, third in the list"); printf("     %s\n", r.why);
	List({ Fx(S, A, nullptr, "effects\\smoke.dds", 0x34) }); Is(LookForFlames(A).burning, "known by fire resistance");
	List({ Fx(H, A, nullptr, nullptr, -1, "Effects\\FlameBody.NIF") }); Is(LookForFlames(A).burning, "known by an attached model");
	List({ fire, acid }); Is(LookForFlames(A).burning, "a later effect does not undo it");
	W(fire + 0x18, 0xDEAD0000); W(fire + 0x30, 0x40000000); List({ fire }); Is(!LookForFlames(A).burning, "dangling pointers are survived");
	g_list[0] = acid; g_list[1] = L; Is(!LookForFlames(A).burning, "a list that runs in a circle ends");
	printf("%d failed\n", bad); return bad != 0;
}
