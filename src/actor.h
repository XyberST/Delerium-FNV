// Read-only access to a game actor's skeleton. Every read goes through ReadProcessMemory, so a wrong offset or a stale
// pointer produces a failed read and a log line instead of a crash.
// Layout (FalloutNV.exe 1.4.0.525; transform offsets verified against NiAVObject's stream loader at 0xA5A510):
//   TESObjectREFR+0x64 -> renderState, renderState+0x14 -> root NiNode
//   NiObjectNET: name char* @0x08 | NiAVObject: parent @0x18, local R@0x34 T@0x58 S@0x64, world R@0x68 T@0x8C S@0x98
//   NiNode: children NiTArray at 0x9C (data @0xA0, end index u16 @0xA6, count u16 @0xA8)
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>
bool Rd(uint32_t addr, void* out, size_t n);
struct WorldXform { float R[9]; float T[3]; float S; };
uint32_t ActorRoot(uint32_t actor);                                   // 0 on failure
bool NodeName(uint32_t node, std::string& out);
bool NodeWorld(uint32_t node, WorldXform& w);
bool NodeWorldUnhidden(uint32_t node, WorldXform& w);             // the same, but a bone scaled to nothing (cut off) is given the place it would have at normal size
// Breadth-first walk of plain NiNode children (max 600 nodes), without the copies under severed limbs. Returns name -> node address.
std::map<std::string, uint32_t> CollectBones(uint32_t root);

// ---- phase 2b additions: node parent/local access, writing, children ----
bool Wr(uint32_t addr, const void* in, size_t n);                    // WriteProcessMemory into our own process; false instead of a crash
uint32_t NodeParent(uint32_t node);                                   // NiAVObject::m_parent @0x18, 0 if none
bool NodeLocal(uint32_t node, WorldXform& l);                         // local R@0x34 T@0x58 S@0x64
bool NodeIsPlainNode(uint32_t node);                                  // NiNode / BSFaceGenNiNode: has a child array
bool NodeChildren(uint32_t node, std::vector<uint32_t>& out);
bool NodeWriteWorld(uint32_t node, const WorldXform& w);
bool NodeWriteLocal(uint32_t node, const WorldXform& l);
// True if the game has attached "dismembered limbs" extra data to this actor (ExtraDismemberedLimbs, type 0x5F: presence bit in the
// extra data list at TESObjectREFR+0x44, bitfield at +8; verified against BaseExtraList::HasType at 0x40FE80).
bool ActorHasDismemberedLimbs(uint32_t actor);
int ActorDismemberFlags(uint32_t actor);                               // the 16-bit limb word of the actor's ExtraDismemberedLimbs (bit n = body part n cut off), -1 when it has none
// Hex of the first 24 bytes of the actor's ExtraDismemberedLimbs (type 0x5F) record, for working out what it stores.
void ActorDismemberDump(uint32_t actor, char* out, size_t n);
