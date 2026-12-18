// World collision for the Delirium body: sample the ground height on a grid around the corpse and turn it into a triangle mesh.
// Pure geometry: the ray cast is passed in, so this is unit-tested against the real engine without the game (tools/ground_test.cpp).
#pragma once
#include <cstdint>
#include <vector>
// What is known about a cell: nothing (the ray hit something too high to be ground), ground at h, or open air (the ray reached zMin without hitting anything).
enum GroundCellState : uint8_t { kCellUnknown = 0, kCellGround = 1, kCellOpen = 2 };
struct GroundGrid {
	float cx = 0, cy = 0, cell = 0.3f; int half = 8;           // grid centre (m), cell size (m), cells each side: (2*half+1)^2 samples
	float zMin = -7.0f, zFree = 0.9f, zMax = 1.35f, zTop = 1.4f;   // rays run from zTop down to zMin; ground up to zFree is accepted outright, up to zMax only when it can be walked up to (stairs), or it is a table or a ledge overhead
	std::vector<float> h; std::vector<uint8_t> ok; int next = 0;
	std::vector<int> redo; size_t redone = 0; bool linked = false;   // cells whose surface is overhead: sampled again from zFree to find the ground beneath it
	int side() const { return 2 * half + 1; }
	int total() const { return side() * side(); }
	int count(uint8_t state) const { int c = 0; for (uint8_t v : ok) c += v == state; return c; }
	bool done() const { return next >= total() && linked && redone >= redo.size(); }
};
// Casts a vertical ray from height top down to height bottom. 1 = hit, height in z; 0 = nothing there; -1 = the ray could not be cast.
typedef int (*GroundRay)(void* ctx, float x, float y, float top, float bottom, float& z);
void GroundInit(GroundGrid& g, float cx, float cy, float cell, int half);                       // the first mesh, around the spot where the actor stood (z 0 = its feet)
void GroundInitFollow(GroundGrid& g, float cx, float cy, float cell, int half, float bodyZ, float fallSpeed);   // a later mesh, around a body at height bodyZ; looks further down the faster it falls
void GroundWork(GroundGrid& g, int maxSamples, GroundRay ray, void* ctx);       // takes up to maxSamples more samples
struct GroundResult {
	bool use = false;                                          // enough is known to replace the old ground
	bool open = false;                                         // part of it is a drop deeper than the rays reach: the mesh must be renewed while the body falls
	float low = 0, floorZ = 0;                                 // lowest ground height; where the safety floor goes
};
// Closes seams, leaves drops open and writes the mesh (no triangles where there is no ground). trusted: the ray layer has seen real ground before, so "nothing there" can be believed.
GroundResult GroundMesh(const GroundGrid& g, bool trusted, std::vector<float>& pos, std::vector<uint32_t>& tri);
