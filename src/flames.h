// Is an actor on fire? The flames are not part of its body: the game keeps every visual effect of a spell, poison or fire in one list, with the actor it is on.
#pragma once
#include <cstdint>
struct FlameLook {
	bool burning = false;      // a fire effect is on it
	int effects = 0;           // magic effects of any kind seen on it
	uint32_t shader = 0;       // FormID of the effect shader that decided it (or of the last one seen)
	char why[160] = "";        // what decided it, or what the unknown effect looks like
};
FlameLook LookForFlames(uint32_t actor);
bool FlamesProven();           // the list has been read with at least one known effect in it this session, so "no flames" can be believed
