// SAVE STATES, the game's side (the true save states plan, .scaffold/savestates/; the owner,
// 2026-12-16: "the game loading it loads it as if it never stopped. everything is EXACTLY as it was
// upon the save").
//
// ONE CALL SITE. SaveState_Point is called once a frame from the patched Graph_TaskSet00, after the
// previous frame's task came back and before the new one is built, and a state is taken and put back
// in the same native call there (recomp_savestate_point). The graphics thread's own registers, taken
// at capture and put back at restore, then describe the same instruction, and its native call chain
// is the same in every game state. The native side holds the rest of the test (every other thread
// parked on a message queue) and the memory; savestates-design.md has the whole design.
//
// After a restore, the runtime's map of loaded code is told again about every overlay the restored
// memory has loaded, from the game's own overlay tables, as it was told when the game loaded each:
// an actor's update or a pause menu page called through a pointer must find its code.
#include "patches.h"
#include "savestate.h"
#include "misc_funcs.h"

#include "array_count.h"
#include "actor.h"
#include "effect.h"
#include "kaleido_manager.h"
#include "play_state.h"
#include "sched.h"
#include "z_actor_dlftbls.h"
#include "z_game_dlftbls.h"

DECLARE_FUNC(s32, recomp_savestate_point, u32 game_quiet);
DECLARE_FUNC(s32, recomp_savestate_rebuild, void);
DECLARE_FUNC(u32, recomp_actor_register, u32 actor_address);
DECLARE_FUNC(void, recomp_actor_reset, void);

#define SAVESTATE_RESTORED 2

// The DMA manager's request queue (z_std_dma.c, static there; its symbol is in the game's table).
extern OSMesgQueue sDmaMgrMsgQueue;

// The scene's lights bound for the renderer (patches/light_list.c), as a scene's init binds them.
void LightList_Bind(PlayState* play);

static void SaveState_Register(RomFile* file, void* loadedRamAddr) {
    if ((loadedRamAddr != NULL) && (file->vromEnd > file->vromStart)) {
        recomp_load_overlays(file->vromStart, loadedRamAddr, file->vromEnd - file->vromStart);
    }
}

static void SaveState_RegisterOverlays(void) {
    s32 i;

    for (i = 0; i < ARRAY_COUNT(gActorOverlayTable); i++) {
        SaveState_Register(&gActorOverlayTable[i].file, gActorOverlayTable[i].loadedRamAddr);
    }
    for (i = 0; i < ARRAY_COUNT(gEffectSsOverlayTable); i++) {
        SaveState_Register(&gEffectSsOverlayTable[i].file, gEffectSsOverlayTable[i].loadedRamAddr);
    }
    for (i = 0; i < ARRAY_COUNT(gGameStateOverlayTable); i++) {
        SaveState_Register(&gGameStateOverlayTable[i].file, gGameStateOverlayTable[i].loadedRamAddr);
    }
    for (i = 0; i < ARRAY_COUNT(gKaleidoMgrOverlayTable); i++) {
        SaveState_Register(&gKaleidoMgrOverlayTable[i].file, gKaleidoMgrOverlayTable[i].loadedRamAddr);
    }
}

void SaveState_Point(void) {
    // The game's half of the quiet test: no task with the scheduler or waiting for it, so nothing
    // writes memory behind the copy, and no request waiting for the DMA manager.
    u32 quiet = (gScheduler.curRSPTask == NULL) && (gScheduler.curRDPTask == NULL) &&
                (gScheduler.audioListHead == NULL) && (gScheduler.gfxListHead == NULL) &&
                MQ_IS_EMPTY(&gScheduler.cmdQueue) && MQ_IS_EMPTY(&sDmaMgrMsgQueue);

    if (recomp_savestate_point(quiet) == SAVESTATE_RESTORED) {
        SaveState_RegisterOverlays();
    }
}

void SaveState_Rebuild(PlayState* play) {
    s32 i;
    Actor* actor;

    if (!recomp_savestate_rebuild()) {
        return;
    }
    // Each actor of the restored scene gets an identity for the renderer again, as Actor_Init gave it.
    recomp_actor_reset();
    for (i = 0; i < ARRAY_COUNT(play->actorCtx.actorLists); i++) {
        for (actor = play->actorCtx.actorLists[i].head; actor != NULL; actor = actor->next) {
            recomp_actor_register((u32)actor);
        }
    }
    LightList_Bind(play);
}
