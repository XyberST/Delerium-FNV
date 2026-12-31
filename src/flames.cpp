#include "flames.h"
#include "actor.h"
#include <cstdio>
#include <cstring>
#include <string>
// FalloutNV.exe 1.4.0.525. ProcessLists 0x11E0E80 + 0x60: BSSimpleList of MagicHitEffect {item, next}. MagicHitEffect: +18 ActiveEffect, +1C the reference it is on, +24 flags (1 = being taken off).
// MagicShaderHitEffect: +30 TESEffectShader, whose textures are at +14C (fill), +158 (particles), +164 (holes), each {vtable, char* path}.
// ActiveEffect +0C EffectItem +14 EffectSetting: +18 model {vtable, char* path}, +68 the actor value that resists it (0x34 = fire resistance).
static const uint32_t kHitEffects = 0x011E0E80 + 0x60, kVtHit = 0x0107B0EC, kVtModelHit = 0x0107B24C, kVtShaderHit = 0x0107B70C;
static bool g_proven;
bool FlamesProven() { return g_proven; }
static std::string Path(uint32_t field) {
	uint32_t p = 0; char b[96] = {}; if (!Rd(field + 4, &p, 4) || p < 0x10000) return "";
	for (int i = 0; i < 95; i++) { if (!Rd(p + i, b + i, 1) || !b[i]) break; if ((unsigned char)b[i] < 32 || (unsigned char)b[i] > 126) return ""; if (b[i] >= 'A' && b[i] <= 'Z') b[i] += 32; }
	return b;
}
static bool Fiery(const std::string& s) { return s.find("fire") != std::string::npos || s.find("flame") != std::string::npos; }
FlameLook LookForFlames(uint32_t actor) {
	FlameLook r; uint32_t node = kHitEffects;
	for (int n = 0; node && n < 512; n++) {
		uint32_t cell[2] = { 0, 0 }, vt = 0, on = 0; if (!Rd(node, cell, 8)) break; node = cell[1]; const uint32_t e = cell[0];
		if (e < 0x10000 || !Rd(e, &vt, 4) || (vt != kVtHit && vt != kVtModelHit && vt != kVtShaderHit)) continue;
		g_proven = true; uint8_t off = 0; if (!Rd(e + 0x1C, &on, 4) || on != actor || !Rd(e + 0x24, &off, 1)) continue;
		r.effects++; std::string look, model; uint32_t sh = 0, id = 0, ae = 0, item = 0, set = 0; int resist = -1;
		if (vt == kVtShaderHit && Rd(e + 0x30, &sh, 4) && sh > 0x10000) { Rd(sh + 0xC, &id, 4); for (uint32_t t : { 0x14Cu, 0x158u, 0x164u }) { const std::string p = Path(sh + t); if (!p.empty()) { if (!look.empty()) look += ", "; look += p; } } }
		uint8_t type = 0; if (Rd(e + 0x18, &ae, 4) && ae > 0x10000 && Rd(ae + 0xC, &item, 4) && item > 0x10000 && Rd(item + 0x14, &set, 4) && set > 0x10000 && Rd(set + 4, &type, 1) && type == 0x10) { Rd(set + 0x68, &resist, 4); model = Path(set + 0x18); }
		const bool fire = resist == 0x34 || Fiery(look) || Fiery(model);
		if (fire || !r.burning) { r.shader = id; snprintf(r.why, sizeof r.why, "shader %08X (%s), resisted by %d%s%s", id, look.empty() ? "no textures" : look.c_str(), resist, model.empty() ? "" : ", model ", model.c_str()); }
		if (fire) { r.burning = true; if (!off) return r; }
	}
	return r;
}
