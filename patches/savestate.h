#ifndef SAVESTATE_H
#define SAVESTATE_H

#include "ultra64.h"

struct PlayState;

// The save state point (patches/savestate.c): called once a frame from the patched Graph_TaskSet00,
// after the previous frame's task came back and before the new one is built.
void SaveState_Point(void);

// Once after a state is put back, from the patched Play_Main: the actor registry and the light list
// rebuilt from the restored play state.
void SaveState_Rebuild(struct PlayState* play);

#endif
