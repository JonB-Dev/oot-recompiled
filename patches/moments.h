#ifndef MOMENTS_H
#define MOMENTS_H

#include "ultra64.h"

struct PlayState;

// The scene's exit writing its flags into the save (patches/harness_warp.c): the game's own
// Play_SaveSceneFlags, except once for a scene a moment loaded in play is leaving, whose record in
// the save is already the moment's. Called where the game's Actor_CleanupContext calls it.
void Moment_SaveSceneFlagsOnExit(struct PlayState* play);

#endif
