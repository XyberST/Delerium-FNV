// The link between Delirium's body and the game's ragdoll ([Drive] Coupling=1). Plain maths, no game calls, so tools/couple_test.py can run exactly this code against a stand-in physics engine.
// The game's ragdoll is the real body: it keeps its own speed, contacts and bounce. Delirium only adds a push to it, never more than a couple of g, and is itself pulled back to the real
// body a little on every step, so the two never drift apart and nothing has to snap.
#pragma once
#include "mathx.h"
struct CoupleCfg {
	float push = 18.0f, pushAngular = 60.0f;          // the most the bodies may be accelerated (m/s^2, rad/s^2)
	float tau = 0.08f, tauAngular = 0.12f;            // how quickly a distance / turn to the target is closed (s)
	float close = 1.5f, closeAngular = 6.0f;          // and at what speed at most (m/s, rad/s)
	float back = 0.12f;                               // how quickly Delirium is pulled back to the real body (s)
	float backTurn = 0.5f;                            // share of that for rotations
	float slack = 0.02f;                              // distance that is left alone (m)
	float give = 0.1f;                                // share of the push left right after the whole body was knocked (it ran into a wall), so it bounces off instead of being pressed on
	float lostFor = 0.3f, lostGap = 1.0f;             // ... once they have been that far apart this long (s), and not again within lostGap (s): moving it is a jolt, so not every few frames
	float lost = 0.35f;                               // mean distance (m) from which Delirium is simply put where the real body is (nobody sees it); the push fades before that
	float calm = 0.2f;                                // share of the push left once a limp body hardly moves
	float hold = 0.0f;                                // helping hand for a body on its feet, 0 to 1: lifts one that sinks at the knees and turns one that topples back towards upright
	float clutch = 0.0f;                              // hands pressed to the belly, 0 to 1 (a gut shot)
	float side = 0.0f;                                // rolls a body that lies on the floor onto its side, 0 to 1, so that it can curl up
};
struct CoupleBody {                                   // 21 parts, metres, the actor's root frame
	int parent[21]; V3 toParentJoint[21], toJoint[21];   // the joint with the parent, in the parent's frame and in the part's own
	float apart = 0, since = 99; int moved = 0;                   // how long they have been that far apart (s); times it was put back
	float strength = 1.0f; int knocks = 0; float age = 0, stand = 0, helped = 0; V3 owedPush{ 0, 0, 0 }, owedTurn{ 0, 0, 0 }; V3 expect[21]; bool known = false; V3 aside[21]{}; float asked[21]{}, stuck[21]{}; V3 askedTo[21]{}; int shoved = 0;   // aside: a push by a living character that Delirium's body has yet to be told of; stuck: how long a part has not given way to one (s). expect: the speed each body should have had by now, had nothing got in its way
};
struct Walker { V3 foot, v; float height, radius; };   // a living character near the body, as an upright cylinder in the same frame (m)
struct CouplePart { V3 p, v, w; Q q; };
// sim: Delirium's parts (changed: pulled back, when 'back' > 0 seconds have been simulated). real: the game's (changed: the new v and w). has: parts with a body of their own that is being driven.
// limp: not trying to stand. first: the bodies are given Delirium's speed outright (the launch). Returns the mean distance between the two (m); 'worst' receives the largest.
float Couple(const CoupleCfg& c, CoupleBody& b, CouplePart* sim, CouplePart* real, const bool* has, float dt, float back, bool limp, bool first, V3 gravity, float* worst, int* worstPart);
// A gut shot's hands and roll for a body that is driven the old way (creatures): given to Delirium's own parts, which the game's bodies follow. dt: seconds the engine has just simulated.
void PainAlone(CouplePart* sim, float dt, float clutch, float side);
// Living characters go first: whatever part of the body is inside one of them is pushed out of its way, and nothing is ever given back, so a ragdoll cannot block anybody. After Couple.
// sim: Delirium's parts, given the same push when 'stepped' (they are about to be written); null = 'real' is Delirium's own body (the old drive). Returns the parts pushed.
int MakeWay(CoupleBody& b, const Walker* w, int n, CouplePart* sim, CouplePart* real, const bool* has, float dt, bool stepped);
