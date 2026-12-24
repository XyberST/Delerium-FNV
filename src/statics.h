// The game's own static collision (walls, stairs, railings, terrain, doors) near a point, as triangles for Delirium.
// Only reads memory, through Rd(): it calls no game function, so a wrong or stale pointer makes a shape disappear instead of crashing.
// Layouts read from FalloutNV.exe 1.4.0.525 and checked against its own code by tools/statics_check.py.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "actor.h"
struct StaticStats { int bodies = 0, near_ = 0, meshes = 0, hulls = 0, boxes = 0, terrain = 0, bad = 0, capped = 0, far_ = 0, flipped = 0; std::string unknown; };
struct StaticTris { std::vector<float> pos; std::vector<uint32_t> tri; size_t count() const { return tri.size() / 3; } };
// hkpWorld: the bhkWorld's pointer at +8. toMetres: metres per Havok unit. The result is in the frame 'root' (metres, the actor's root: rotation R, translation T in game units).
// centre, radius, up, down: the box to collect, metres in that frame. Returns false when the world could not be read.
bool GatherStatics(uint32_t hkpWorld, const WorldXform& root, float unitToMetres, const float centre[3], float radius, float up, float down, size_t maxTris, StaticTris& out, StaticStats& st);
// The same in slices, so that one frame does not carry all of it: fill in the first block, StaticsBegin lists the bodies, StaticsWork reads them for about ms milliseconds (one body at least; < 0: to the end)
// and returns true once out is complete.
struct StaticsJob {
	WorldXform root; float unitToMetres = 1, centre[3] = { 0, 0, 0 }, radius = 5, up = 3, down = 8; size_t maxTris = 20000;
	StaticTris out; StaticStats st; bool done = false;
	struct Item { uint32_t body, shape; }; std::vector<Item> list; size_t next = 0;
};
bool StaticsBegin(StaticsJob& j, uint32_t hkpWorld);
bool StaticsWork(StaticsJob& j, double ms);
// The triangles in square tiles, nearest to the centre first, each small enough to hand to the engine in one go (it indexes a mesh as a whole). pos: 9 floats a triangle; dist: metres from the centre.
struct StaticTile { std::vector<float> pos; float dist = 0; };
std::vector<StaticTile> StaticsTiles(const StaticTris& t, const float centre[3], float radius);
// Distance straight down from p to the nearest triangle (either side), -1 if none; facing: +1 the triangle faces up, -1 it faces down.
float StaticsBelow(const StaticTris& t, const float p[3], float& facing);
