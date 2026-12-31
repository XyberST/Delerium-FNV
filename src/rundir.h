// Someone shot while running: which way they ran next to which way the bullet flew decides how much of the run is left. Pure sums, tested by tools/rundir_test.cpp.
#pragma once
#include <algorithm>
struct RunShot {
	float along;               // the speed along the run it should end up with (m/s)
	float left;                // the part of the run that is left: what counts for tripping over (m/s)
	float met;                 // -1 = ran straight into the bullet, 0 = across it, 1 = ran straight away from it
};
constexpr float kRunDirSpeed = 1.5f, kRunStopped = 0.3f, kRunShove = 0.3f;     // slower than this is walking, and left alone; what is left of a run into the bullet; what is left of the bullet's shove on someone running away
// run: running speed; now: the speed along the run the game's ragdoll has already (its own kick included); c: cosine between the run and the bullet
inline RunShot RunIntoShot(float run, float now, float c) {
	c = std::max(-1.0f, std::min(c, 1.0f));
	const float t = std::max(0.0f, std::min((std::max(c, -c) - 0.3f) / 0.5f, 1.0f));      // from the side: nothing; from about 37 degrees off on: all of it
	RunShot r{ std::max(now, run), run, c < 0 ? -t : t };
	if (now < 0) r.along = now + run;                                                      // kicked back harder than it ran: the run is taken off that, as without this
	if (run < kRunDirSpeed || t <= 0) return r;
	if (c < 0) {                                                                           // into the bullet: stopped, at most sent back as fast as the game's kick does it
		r.left = run * (1.0f - (1.0f - kRunStopped) * t);
		r.along = now < 0 ? now + r.left : r.along + (run * kRunStopped - r.along) * t;
	} else if (now > run) r.along = run + (now - run) * (1.0f - (1.0f - kRunShove) * t);   // away from it: runs on, hardly shoved
	return r;
}
