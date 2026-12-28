// Faces of the dying: pain while the body still fights, cramps with a gut shot, then the face goes slack. People only (creatures have no face controls).
// The game's own face system does the drawing. This writes to its "animation" layer, sees that the game took it, and empties the layer again, so a head is only redrawn when its face has changed.
#pragma once
#include <cstdint>
struct FaceCfg { bool on = true; float strength = 1.0f, rate = 20.0f, closed = 0.25f; };
struct FacePose { float e[15], m[17], p[16]; };                      // the game's expressions, modifiers (lids, brows, eyes) and phonemes (mouth), 0 to 1 each
struct FaceIn {                                                      // what the body is doing
	float t = 0;                                                       // seconds since it was hit
	float pain = 1;                                                    // 1 = fighting, 0 = nothing left
	float cramp = 0;                                                   // 0 to 1: a gut shot, it comes in waves
	bool gape = false;                                                 // burning, drowning, falling: mouth wide open
	bool out = false;                                                  // dead at once: shot in the head
};
void FaceTarget(const FaceIn& in, const float seed[8], float closedChance, float strength, FacePose& out);   // no game needed: tools/face_test.cpp
void FaceSetup(const FaceCfg& c);
bool FaceStart(uint32_t actor, unsigned id, const char* name);     // false when it has no face to move
void FaceFeed(uint32_t actor, const FaceIn& in);                   // every frame while the body is simulated; when it stops, the face goes slack
void FaceDrop(uint32_t actor);                                     // the head is gone
void FaceTick(float dt);
void FaceReset();                                                  // a save was loaded: forget everything, touch nothing
int FaceCount();
