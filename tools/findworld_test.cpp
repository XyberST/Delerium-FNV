// The world lookup of src/pick.cpp on made-up memory: a body that lies indoors while the game's global pointer still names the outdoor world.
// zig c++ -target x86-linux-musl -std=c++17 -Isrc -Itools/stub -fno-sanitize=undefined tools/findworld_test.cpp -o findworld_test && ./findworld_test
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
static std::map<uint32_t, uint32_t> mem;
static bool Fake(uint32_t a, void* out, size_t n) { for (size_t i = 0; i < n; i += 4) { auto f = mem.find(a + (uint32_t)i); if (f == mem.end()) return false; memcpy((char*)out + i, &f->second, 4); } return true; }
bool Rd(uint32_t a, void* o, size_t n) { return Fake(a, o, n); }
bool Wr(uint32_t, const void*, size_t) { return false; }
void Log(const char*, ...) {}
#include "pick.cpp"
static void Block(uint32_t a, int n) { for (int i = 0; i < n; i++) mem.emplace(a + i * 4, 0); }
int main() {
	const uint32_t out = 0x18600000, in = 0x18700000, hOut = 0x20000000, hIn = 0x21000000, actor = 0x19000000, cell = 0x19100000, extra = 0x19200000; int bad = 0; char how[200];
	for (uint32_t w : { out, in }) { Block(w, 64); mem[w] = 0x10C40B4; mem[w + 8] = w == out ? hOut : hIn; }
	Block(cell, 128); Block(extra, 64); mem[actor + 0x40] = cell; mem[cell + 0x20] = out; mem[cell + 0x60] = extra; mem[extra + 0x10] = in; mem[0x011CA0D8] = out; mem[0x011DEA3C] = 0;
	auto check = [&](const char* what, uint32_t got, uint32_t want) { printf("%s %s: %08X (%s)\n", got == want ? "ok  " : "FAIL", what, got, how); bad += got != want; };
	check("indoors, the global pointer is the outdoor world", PickFindWorld(actor, hIn, how, sizeof how), in);
	PickSetWorld(out); check("indoors, cached", PickFindWorld(actor, hIn, how, sizeof how), in);
	check("outdoors again", PickFindWorld(actor, hOut, how, sizeof how), out);
	mem[extra + 0x10] = 0; g_cacheWorld = 0; PickSetWorld(out); check("indoors, its world cannot be found: none, not the wrong one", PickFindWorld(actor, hIn, how, sizeof how), 0);
	PickSetWorld(in); check("indoors, the hook already has it", PickFindWorld(actor, hIn, how, sizeof how), in);
	return bad;
}
