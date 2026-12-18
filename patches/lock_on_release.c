// A SECOND Z PRESS RELEASES THE LOCK (2026-12-16, the owner's two reports: "I cannot deselect a Z
// target ... it just reselects it. Or sometimes it'll switch enemies back and forth", and the
// spinning arrow sitting over another enemy while the reticle circles the one locked on).
//
// The game's rule, in Switch targeting (z_player.c, Player_UpdateZTargeting): a second Z press
// goes to the actor the arrow hovers over, the nearest attention actor other than the one locked
// on (Attention_FindActor below), and releases only when there is none. So with another enemy, a
// sign or a person in range the lock moves there instead of letting go, and back again on the
// next press; the arrow over that other actor is the game marking where the press will go. The
// game's own way out is to hold the stick back, which hides the arrow (Attention_Update) so the
// press finds nothing and releases.
//
// THE FIX, the Gameplay row Z again releases (on by default; tried as a Debugging switch and confirmed
// by the owner on 2026-12-17): in Switch targeting, while a lock is held, no next target is offered,
// exactly as holding back does. The arrow no longer marks another actor and the second press lets go;
// to change targets, release, face the other one and press again. Hold targeting and everything else
// stay as the game made them, and the row off is the game's rule.

#include "patches.h"

#include "libc64/math64.h"
#include "actor.h"
#include "play_state.h"
#include "player.h"
#include "save.h"

// The Z again releases row (src/ui/ui_settings.h, z_release): 1 on, 0 the game's rule.
DECLARE_FUNC(u32, recomp_z_release, void);

// z_actor.c's own, which the search below shares with it.
extern Actor* sNearestAttentionActor;
extern Actor* sPrioritizedAttentionActor;
extern f32 sNearestAttentionActorDistSq;
extern f32 sBgmEnemyDistSq;
extern s32 sHighestAttentionPriority;
extern s16 sAttentionPlayerRotY;
extern u8 sAttentionCategorySearchOrder[12];
void Attention_FindActorInCategory(PlayState* play, ActorContext* actorCtx, Player* player, u32 actorCategory);

// @recomp Patched to offer no next target while Switch targeting holds a lock, when the row is on.
// Reproduced from z_actor.c; the search still runs in full, because it also picks the enemy
// the battle music follows.
RECOMP_PATCH Actor* Attention_FindActor(PlayState* play, ActorContext* actorCtx, Actor** attentionActorP, Player* player) {
    s32 i;
    u8* category;

    sNearestAttentionActor = sPrioritizedAttentionActor = NULL;
    sNearestAttentionActorDistSq = sBgmEnemyDistSq = MAXFLOAT;
    sHighestAttentionPriority = 0x7FFFFFFF; // INT32_MAX in the original

    if (!Player_InCsMode(play)) {
        category = &sAttentionCategorySearchOrder[0];
        actorCtx->attention.bgmEnemy = NULL;
        sAttentionPlayerRotY = player->actor.shape.rot.y;

        for (i = 0; i < 3; i++, category++) {
            Attention_FindActorInCategory(play, actorCtx, player, *category);
        }

        if (sNearestAttentionActor == NULL) {
            for (; i < 12; i++, category++) {
                Attention_FindActorInCategory(play, actorCtx, player, *category);
            }
        }
    }

    if (sNearestAttentionActor == NULL) {
        *attentionActorP = sPrioritizedAttentionActor;
    } else {
        *attentionActorP = sNearestAttentionActor;
    }

    if ((player->focusActor != NULL) && (gSaveContext.zTargetSetting == Z_TARGET_SETTING_SWITCH) &&
        (recomp_z_release() != 0)) {
        *attentionActorP = NULL;
    }

    return *attentionActorP;
}
