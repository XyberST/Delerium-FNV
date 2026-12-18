#include <cstdio>
#include "actor.h"
#include <windows.h>
#include <deque>
#include <cstring>

#ifdef _MSC_VER
// A fault inside the copy is caught and reported as a failed read. Far cheaper than a system call per access.
static bool Copy(void* dst, const void* src, size_t n) { __try { memcpy(dst, src, n); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } }
bool Rd(uint32_t addr, void* out, size_t n) { return addr >= 0x10000 && Copy(out, (const void*)(uintptr_t)addr, n); }
#else
bool Rd(uint32_t addr, void* out, size_t n) {
	if (addr < 0x10000) return false;
	SIZE_T got = 0; return ReadProcessMemory(GetCurrentProcess(), (LPCVOID)(uintptr_t)addr, out, n, &got) && got == n;
}
#endif
static bool Rd32(uint32_t a, uint32_t& v) { return Rd(a, &v, 4); }
uint32_t ActorRoot(uint32_t actor) {
	uint32_t rs = 0, root = 0;
	if (!Rd32(actor + 0x64, rs) || !rs) return 0;
	if (!Rd32(rs + 0x14, root)) return 0;
	return root;
}
bool NodeName(uint32_t node, std::string& out) {
	uint32_t p = 0; if (!Rd32(node + 0x08, p) || !p) return false;
	char buf[64] = {}; if (!Rd(p, buf, 63)) { for (int i = 0; i < 63; i++) if (!Rd(p + i, &buf[i], 1)) { buf[i] = 0; break; } }
	buf[63] = 0; out = buf; return !out.empty();
}
bool NodeWorld(uint32_t node, WorldXform& w) {
	return Rd(node + 0x68, w.R, 36) && Rd(node + 0x8C, w.T, 12) && Rd(node + 0x98, &w.S, 4);
}
std::map<std::string, uint32_t> CollectBones(uint32_t root) {
	std::map<std::string, uint32_t> out; std::deque<uint32_t> q; q.push_back(root); size_t seen = 0;
	const uint32_t kNiNodeVtbl = 0x109B5AC, kFaceGenVtbl = 0x10660DC;
	while (!q.empty() && seen < 600) {
		uint32_t n = q.front(); q.pop_front(); seen++;
		std::string name; const bool named = NodeName(n, name);
		// Cutting a limb off makes the game clone that part of the skeleton, bone names included, and hang it on a new "DismemberedLimb.." node near the root (0x8B52A0). Those bones are the loose
		// limb's: being nearer the root they used to be found first, so a severed head was driven as part of the corpse and stayed stuck to it.
		if (named && n != root && name.compare(0, 15, "DismemberedLimb") == 0) continue;
		if (named) out.emplace(name, n);
		uint32_t vt = 0; if (!Rd32(n, vt)) continue;
		if (n != root && vt != kNiNodeVtbl && vt != kFaceGenVtbl) continue;        // geometry and other leaf types have no child array
		uint32_t data = 0; uint16_t end = 0; if (!Rd32(n + 0xA0, data) || !Rd(n + 0xA6, &end, 2) || !data || end > 512) continue;
		for (uint32_t i = 0; i < end; i++) { uint32_t c = 0; if (Rd32(data + 4 * i, c) && c) q.push_back(c); }
	}
	return out;
}

#ifdef _MSC_VER
bool Wr(uint32_t addr, const void* in, size_t n) { return addr >= 0x10000 && Copy((void*)(uintptr_t)addr, in, n); }
#else
bool Wr(uint32_t addr, const void* in, size_t n) {
	if (addr < 0x10000) return false;
	SIZE_T got = 0; return WriteProcessMemory(GetCurrentProcess(), (LPVOID)(uintptr_t)addr, in, n, &got) && got == n;
}
#endif
static bool NodeWorldUnhidden(uint32_t node, WorldXform& w, int depth) {
	WorldXform l, p; if (depth > 40 || !NodeWorld(node, w)) return false;
	if (w.S > 0.05f) return true;
	const uint32_t par = NodeParent(node); if (!par || !NodeLocal(node, l) || !NodeWorldUnhidden(par, p, depth + 1)) return false;
	for (int r = 0; r < 3; r++) { for (int c = 0; c < 3; c++) w.R[r * 3 + c] = p.R[r * 3] * l.R[c] + p.R[r * 3 + 1] * l.R[3 + c] + p.R[r * 3 + 2] * l.R[6 + c]; w.T[r] = p.T[r] + p.S * (p.R[r * 3] * l.T[0] + p.R[r * 3 + 1] * l.T[1] + p.R[r * 3 + 2] * l.T[2]); }
	w.S = p.S; return true;
}
bool NodeWorldUnhidden(uint32_t node, WorldXform& w) { return NodeWorldUnhidden(node, w, 0); }
uint32_t NodeParent(uint32_t node) { uint32_t p = 0; return Rd32(node + 0x18, p) ? p : 0; }
bool NodeLocal(uint32_t node, WorldXform& l) { return Rd(node + 0x34, l.R, 36) && Rd(node + 0x58, l.T, 12) && Rd(node + 0x64, &l.S, 4); }
bool NodeIsPlainNode(uint32_t node) { uint32_t vt = 0; return Rd32(node, vt) && (vt == 0x109B5AC || vt == 0x10660DC); }
bool NodeChildren(uint32_t node, std::vector<uint32_t>& out) {
	uint32_t data = 0; uint16_t end = 0; if (!Rd32(node + 0xA0, data) || !Rd(node + 0xA6, &end, 2) || !data || end > 512) return false;
	for (uint32_t i = 0; i < end; i++) { uint32_t c = 0; if (Rd32(data + 4 * i, c) && c) out.push_back(c); }
	return true;
}
bool NodeWriteWorld(uint32_t node, const WorldXform& w) { return Wr(node + 0x68, w.R, 36) && Wr(node + 0x8C, w.T, 12) && Wr(node + 0x98, &w.S, 4); }
bool NodeWriteLocal(uint32_t node, const WorldXform& l) { return Wr(node + 0x34, l.R, 36) && Wr(node + 0x58, l.T, 12) && Wr(node + 0x64, &l.S, 4); }
bool ActorHasDismemberedLimbs(uint32_t actor) { uint8_t b = 0; return Rd(actor + 0x44 + 8 + (0x5F >> 3), &b, 1) && (b & (1 << (0x5F & 7))) != 0; }

int ActorDismemberFlags(uint32_t actor) {
	uint32_t e = 0; Rd(actor + 0x44 + 4, &e, 4);
	for (int i = 0; i < 64 && e > 0x10000; i++) {
		uint8_t type = 0; if (!Rd(e + 4, &type, 1)) break;
		if (type == 0x5F) { uint16_t w = 0; return Rd(e + 12, &w, 2) ? (int)w : -1; }
		uint32_t nx = 0; if (!Rd(e + 8, &nx, 4)) break; e = nx;
	}
	return -1;
}
void ActorDismemberDump(uint32_t actor, char* out, size_t n) {
	out[0] = 0; uint32_t e = 0; Rd(actor + 0x44 + 4, &e, 4);                                   // BaseExtraList: vtable, head of the data chain, presence bits
	for (int i = 0; i < 64 && e > 0x10000; i++) {
		uint8_t type = 0; if (!Rd(e + 4, &type, 1)) break;
		if (type == 0x5F) { uint8_t b[24] = {}; Rd(e, b, 24); size_t k = 0; for (int j = 8; j < 24 && k + 3 < n; j++) k += snprintf(out + k, n - k, "%02X ", b[j]); return; }
		uint32_t nx = 0; if (!Rd(e + 8, &nx, 4)) break; e = nx;
	}
	snprintf(out, n, "record not found");
}
