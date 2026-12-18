// A TAP ONLY TAKES THE ITEM OUT (the owner, 2026-12-16: "press the button, link would just take it out
// and hold it, and then i can either hold my fire while aim orrrr if i press and hold the original
// control rather than just press, it will take it out and hold it back as it normally would").
//
// The game's rule (z_player.c, Player_UpperAction_ChangeHeldItem): once an item being taken out is
// in Link's hand, the item is used, whether or not its button is still held. For the bow, the
// slingshot, the hookshots and the boomerang, use means pulling back, and a button already let go
// means letting fly, so a tap takes the item out and shoots or throws it straight away.
//
// With the Debugging switch "Tap takes the item out" on, those items are used on the way out only
// while their button is still held: held, they pull back as the game made them; tapped, they stay in
// Link's hand. From there the item's button or Fire while aiming (patches/fire_aim.c) pulls back
// while held and shoots when let go, as the game does for an item already in hand. Every other item
// keeps the game's rule.

#include "patches.h"

#include "play_state.h"
#include "player.h"

DECLARE_FUNC(u32, recomp_item_ready, void);

// z_player.c's own, which the reproduced function shares with it (patches/game_static_syms.toml).
extern s32 sUseHeldItem;
extern s32 sHeldItemButtonIsHeldDown;
extern UpperActionFunc sItemActionUpdateFuncs[];
void Player_SetUpperActionFunc(Player* this, UpperActionFunc upperActionFunc);
s8 Player_ItemToItemAction(s32 item);
s32 Player_CheckForIdleAnim(Player* this);
void Player_WaitToFinishItemChange(PlayState* play, Player* this);
void Player_AnimPlayOnce(PlayState* play, Player* this, LinkAnimationHeader* anim);
LinkAnimationHeader* Player_GetIdleAnim(Player* this);

#define IDLE_ANIM_NONE 0

// The items Fire while aiming fires: the bows, the slingshot, the hookshots and the boomerang.
static s32 ItemReady_Aimable(s32 itemAction) {
    return ((itemAction >= PLAYER_IA_BOW) && (itemAction <= PLAYER_IA_LONGSHOT)) ||
           (itemAction == PLAYER_IA_BOOMERANG);
}

// @recomp Patched so an aimable item taken out by a tap is not used, when the switch is on.
// Reproduced from z_player.c.
RECOMP_PATCH s32 Player_UpperAction_ChangeHeldItem(Player* this, PlayState* play) {
    s32 useOnArrival = (this->modelAnimType != PLAYER_ANIMTYPE_3) && (play->shootingGalleryStatus == 0);

    if ((recomp_item_ready() != 0) && ItemReady_Aimable(this->heldItemAction)) {
        useOnArrival = useOnArrival && sHeldItemButtonIsHeldDown;
    }

    if (LinkAnimation_Update(play, &this->upperSkelAnime) ||
        ((Player_ItemToItemAction(this->heldItemId) == this->heldItemAction) &&
         (sUseHeldItem = (sUseHeldItem || useOnArrival)))) {
        Player_SetUpperActionFunc(this, sItemActionUpdateFuncs[this->heldItemAction]);
        this->unk_834 = 0;
        this->idleType = PLAYER_IDLE_DEFAULT;
        sHeldItemButtonIsHeldDown = sUseHeldItem;

        return this->upperActionFunc(this, play);
    }

    if (Player_CheckForIdleAnim(this) != IDLE_ANIM_NONE) {
        Player_WaitToFinishItemChange(play, this);
        Player_AnimPlayOnce(play, this, Player_GetIdleAnim(this));
        this->idleType = PLAYER_IDLE_DEFAULT;
    } else {
        Player_WaitToFinishItemChange(play, this);
    }

    return true;
}
