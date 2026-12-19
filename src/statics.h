// The game's own static collision (walls, stairs, railings, terrain, doors) near a point, as triangles for Delirium.
// Only reads memory, through Rd(): it calls no game function, so a wrong or stale pointer makes a shape disappear instead of crashing.
// Layouts read from FalloutNV.exe 1.4.0.525 and checked against its own code by tools/statics_check.py.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
struct WorldXform;
struct StaticStats { int bodies = 0, near_ = 0, meshes = 0, hulls = 0, boxes = 0, terrain = 0, bad = 0, capped = 0, far_ = 0, flipped = 0; std::string unknown; };
struct StaticTris { std::vector<float> pos; std::vector<uint32_t> tri; size_t count() const { return tri.size() / 3; } };
// hkpWorld: the bhkWorld's pointer at +8. toMetres: metres per Havok unit. The result is in the frame 'root' (metres, the actor's root: rotation R, translation T in game units).
// centre, radius, up, down: the box to collect, metres in that frame. Returns false when the world could not be read.
bool GatherStatics(uint32_t hkpWorld, const WorldXform& root, float unitToMetres, const float centre[3], float radius, float up, float down, size_t maxTris, StaticTris& out, StaticStats& st);
// Distance straight down from p to the nearest triangle (either side), -1 if none; facing: +1 the triangle faces up, -1 it faces down.
float StaticsBelow(const StaticTris& t, const float p[3], float& facing);
