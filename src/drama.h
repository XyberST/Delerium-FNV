// [Reactions] Strength: one knob for how much a dying body acts up. 1 = the engine's own numbers, 1.5 = default, 2 = a lot. Shared with tools/drama_test.py.
#pragma once
#include <algorithm>
struct DramaParam { const char* name; float value; };
inline int DramaParams(float d, DramaParam* o) {                  // NMShot_Standing parameters
	const float x = std::max(-0.5f, std::min(d - 1.0f, 1.5f)), pain = 1.0f + 2.0f * x, spin = 40.0f + 20.0f * x;
	const DramaParam p[] = { { "shotSpinePainMultiplierL", pain }, { "shotSpinePainMultiplierH", 2 * pain }, { "shotSpinePainTwistMultiplierL", 0.5f * pain }, { "shotSpinePainTwistMultiplierH", 1.5f * pain },
		{ "shotSpinePainTimeL", 0.5f * pain }, { "shotSpinePainTimeH", 1.5f * pain }, { "shotLeanAmount", 0.3f + 0.1f * x }, { "shotUprightStiffness", 3.0f + 3.0f * x }, { "shockSpinMin", spin }, { "shockSpinMax", 2 * spin } };
	int n = 0; for (const DramaParam& q : p) o[n++] = q; return n;
}
inline float DramaPush(float d) { return 1.0f + 0.8f * std::max(-0.5f, std::min(d - 1.0f, 1.5f)); }   // the muscles' push while it is fighting (not once it lies limp)
inline float DramaTime(float d) { return 0.5f + 0.5f * std::max(0.2f, std::min(d, 2.5f)); }            // how long it keeps its feet and struggles
