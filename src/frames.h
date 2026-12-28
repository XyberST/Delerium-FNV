// Which way the parts of a trunk face, from where its joints are. A super mutant's spine bones do not turn the way a man's do, so their own axes cannot be trusted (tools/hunch_test.py).
#pragma once
#include <algorithm>
#include <cmath>
#include "mathx.h"
static const int kTrunk[5] = { 0, 7, 8, 9, 10 }, kTrunkNext[5] = { 7, 8, 9, 10, 11 };     // pelvis and the four spine parts; the joint above each
inline Q SwingTo(V3 a, V3 b) {                                                             // the smallest turn that takes direction a to direction b
	const float la = len(a), lb = len(b); if (la < 1e-6f || lb < 1e-6f) return { 0, 0, 0, 1 }; a = a * (1 / la); b = b * (1 / lb);
	const float d = dot(a, b); if (d < -0.9999f) { V3 c = cross(a, std::fabs(a.x) < 0.7f ? V3{ 1, 0, 0 } : V3{ 0, 1, 0 }); c = c * (1 / len(c)); return { c.x, c.y, c.z, 0 }; }
	const V3 c = cross(a, b); return norm(Q{ c.x, c.y, c.z, 1 + d });
}
// An up / left / forward frame for each trunk part. False when the joints lie on top of each other (cut off, not loaded): then nothing is written.
inline bool TrunkFrames(const V3 at[21], Q out[5]) {
	V3 hip = at[1] - at[4], sh = at[13] - at[17]; const float lh = len(hip), ls = len(sh); if (!(lh > 1e-3f && ls > 1e-3f)) return false; hip = hip * (1 / lh); sh = sh * (1 / ls); Q q[5];
	for (int k = 0; k < 5; k++) {
		V3 up = at[kTrunkNext[k]] - at[kTrunk[k]]; const float lu = len(up); if (!(lu > 1e-3f)) return false; up = up * (1 / lu);
		const float b = std::min(1.0f, k / 3.0f); V3 side = hip * (1 - b) + sh * b; side = side - up * dot(side, up); const float l = len(side); if (!(l > 0.1f)) return false; side = side * (1 / l);
		const V3 f = cross(up, side); const float R[9] = { side.x, f.x, up.x, side.y, f.y, up.y, side.z, f.z, up.z }; q[k] = fromMat(R);
	}
	for (int k = 0; k < 5; k++) out[k] = q[k]; return true;
}
