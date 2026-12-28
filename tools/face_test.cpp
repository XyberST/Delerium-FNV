// src/face.cpp on made-up memory, with a stand-in for the game's own face update (blink and speech layer, animation layer, "dead" wipe).
// zig c++ -target x86-linux-musl -std=c++17 -Isrc -Itools/stub -fno-sanitize=undefined tools/face_test.cpp -o face_test && ./face_test
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
static uint8_t M[0x4000]; static const uint32_t B = 0x20000000; static int stray = 0; static std::string lastLog; static bool allowWrite[0x4000];
bool Rd(uint32_t a, void* o, size_t n) { if (a < B || a + n > B + sizeof M) return false; memcpy(o, M + (a - B), n); return true; }
bool Wr(uint32_t a, const void* i, size_t n) { if (a < B || a + n > B + sizeof M) { stray++; return false; } for (size_t k = 0; k < n; k++) if (!allowWrite[a - B + k]) stray++; memcpy(M + (a - B), i, n); return true; }
void Log(const char* f, ...) { char b[600]; va_list v; va_start(v, f); vsnprintf(b, sizeof b, f, v); va_end(v); lastLog = b; }
#include "face.cpp"
static const uint32_t ACT = B, ROOT = B + 0x400, NODE = B + 0x800, DATA = B + 0x1000, VAL = B + 0x2000;
uint32_t ActorRoot(uint32_t) { return ROOT; }
std::map<std::string, uint32_t> CollectBones(uint32_t) { return { { "BSFaceGenNiNodeBiped", NODE } }; }
static uint32_t& U(uint32_t a) { return *(uint32_t*)(M + (a - B)); } static float* V(int layer, int k) { return (float*)(M + (VAL - B) + (layer * 3 + k) * 0x80); }
static int redraws; static bool visible;
static void Make() {
	memset(M, 0, sizeof M); memset(allowWrite, 0, sizeof allowWrite); U(ACT) = 0x1086A6C; U(ACT + 0xC) = 0x1234; U(ACT + 0x108) = 1; U(NODE) = kNodeVt; U(NODE + 0xAC) = DATA; U(DATA) = kAnimVt; const int* set[3] = { kSpeech, kAnim, kShown };
	for (int l = 0; l < 3; l++) for (int k = 0; k < 3; k++) { uint32_t b = DATA + set[l][k]; U(b) = kBlockVt; U(b + 12) = VAL + (l * 3 + k) * 0x80; U(b + 16) = kCount[k]; for (int i = 0; i < kCount[k] * 4; i++) allowWrite[VAL - B + (l * 3 + k) * 0x80 + i] = true; }
	allowWrite[DATA - B + 0x18C] = true; redraws = 0; visible = true; FaceReset(); stray = 0; lastLog.clear();
}
static void GameDies() { M[DATA - B + 0x18E] = 1; M[DATA - B + 0x18C] = 1; U(ACT + 0x108) = 2; for (int l = 0; l < 2; l++) for (int k = 0; k < 3; k++) memset(V(l, k), 0, kCount[k] * 4); V(0, 1)[0] = V(0, 1)[1] = 1; memcpy(V(2, 1), V(0, 1), 68); }
static void GameFrame() {
	if (!visible) return; M[DATA - B + 0x18C] = 0; bool changed = false;
	for (int k = 0; k < 3; k++) { bool any = false; for (int i = 0; i < kCount[k]; i++) { const float q = V(1, k)[i]; if (q < 0 || q > 1) { printf("FAIL value %f out of range\n", q); stray++; } any |= q > 0; } if (any) { memcpy(V(2, k), V(1, k), kCount[k] * 4); changed = true; } }
	redraws += changed;
}
static bool AnimEmpty() { for (int k = 0; k < 3; k++) for (int i = 0; i < kCount[k]; i++) if (V(1, k)[i] != 0) return false; return true; }
int main() {
	int bad = 0; auto ok = [&](const char* w, bool c) { printf("%s %s\n", c ? "ok  " : "FAIL", w); bad += !c; }; FaceCfg c; const float dt = 1 / 120.0f;
	for (int seed = 0; seed < 40 && !bad; seed++) {                                              // a gut shot: 1.5 s up, 5 s curled, dead for the game after 3 s
		std::srand(seed); Make(); c.closed = 0.25f; FaceSetup(c); if (!FaceStart(ACT, 1, "man")) { ok("starts", false); break; } float pained = 0, squeezed = 0, wipedFor = 0, late = 0; int n = 0, quiet = 0, after = 0;
		for (float t = 0; t < 14; t += dt, n++) {
			if (t < 6.5f) { FaceIn f; f.t = t; f.pain = t < 1.5f ? 1 : 0.85f; f.cramp = 1; FaceFeed(ACT, f); }
			if (n == 360) GameDies(); FaceTick(dt); const int r0 = redraws; GameFrame(); after += t > 11 && redraws != r0;
			if (t > 0.5f && t < 6) { pained = std::max(pained, V(2, 0)[13]); squeezed = std::max(squeezed, V(2, 1)[0]); if (n > 360 && V(2, 0)[13] < 0.1f) wipedFor += dt; } if (t > 3.2f && t < 6.4f) { quiet++; late += redraws != r0; }
		}
		const bool good = pained > 0.6f && squeezed > 0.4f && wipedFor < 0.06f && !FaceCount() && AnimEmpty() && V(2, 0)[13] < 0.2f && V(2, 2)[0] > 0.15f && V(0, 1)[0] == V(2, 1)[0] && after == 0 && !stray && late / quiet < 0.3f;
		if (!good || seed == 0) { printf("     seed %d: pain %.2f, lids %.2f, blank for %.3f s after the wipe, dead face lids %.2f jaw %.2f pain %.2f; redrawn on %.0f%% of frames while curled up, %d after the end; %s\n", seed, pained, squeezed, wipedFor, V(2, 1)[0], V(2, 2)[0], V(2, 0)[13], 100 * late / quiet, after, lastLog.c_str()); ok("gut shot", good); }
	}
	Make(); c.on = true; FaceSetup(c); FaceStart(ACT, 2, "head shot"); float at = 9; for (float t = 0; t < 3; t += dt) { if (t < 1) { FaceIn f; f.t = t; f.out = true; FaceFeed(ACT, f); } FaceTick(dt); GameFrame(); if (at > 8 && V(2, 2)[0] > 0.12f) at = t; if (V(2, 0)[13] > 0.2f) bad++; } ok("head shot: slack at once, no pain", at < 0.4f);
	Make(); FaceStart(ACT, 3, "out of sight"); visible = false; for (float t = 0; t < 20; t += dt) { FaceIn f; f.t = t; if (t < 5) FaceFeed(ACT, f); if (t > 2 && !M[DATA - B + 0x18E]) GameDies(); FaceTick(dt); GameFrame(); if (t > 15) visible = true; } ok("not drawn while out of sight, drawn when seen again", V(2, 2)[0] > 0.15f && !FaceCount() && AnimEmpty() && redraws < 10);
	Make(); FaceStart(ACT, 4, "revived"); for (float t = 0; t < 2; t += dt) { FaceIn f; f.t = t; FaceFeed(ACT, f); if (t > 1) U(ACT + 0x108) = 0; FaceTick(dt); GameFrame(); } ok("alive again: its own face", !FaceCount() && AnimEmpty());
	Make(); U(DATA + 0x38 + 16) = 99; ok("unknown layout: refused, nothing written", !FaceStart(ACT, 5, "odd") && !stray);
	Make(); FaceStart(ACT, 6, "gone"); FaceTick(dt); U(ACT + 0xC) = 0x9999; const int s0 = stray; memset(allowWrite, 0, sizeof allowWrite); FaceTick(dt); FaceTick(dt); ok("another actor in its place: nothing written", !FaceCount() && stray == s0);
	Make(); c.on = false; FaceSetup(c); ok("switched off", !FaceStart(ACT, 7, "off"));
	printf("%d failed\n", bad); return bad > 0;
}
