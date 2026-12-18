// FIRE WHILE AIMING (the user, 2026-11-22: "set a specific key, button to shoot when something like
// longshot, hookshot, bow, boomerang, slingshot or any other aimable item ... when aiming ... more like
// a modern trigger like R2/right trigger"; "must also work for those items while z targeting too";
// "its up and ready, press down on the key/button pulls back/holds it and let go fires").
//
// AN ADDED CONTROL, NOT A REPLACEMENT (the owner, 2026-12-16: "I don't necessarily want to hide the
// real C press, and instead what I would want to do is make the fire while aim an additional control
// rather than a replacement so user can do either"). With an aimable item in hand the game sees the
// item's own button held while either it or the control is held, and pressed when either is pressed,
// so the control does exactly what the button does: pressing pulls back and holds, letting go fires.
// Confirmed by the owner in play the same day.
//
// The replacement it took over from, as first released, went wrong twice, which is why nothing here
// hides the item's button or touches the draw:
// - Hiding the button the boomerang's wind-up began from made the game throw it at once, since it
//   throws the moment that button is let go (z_player.c, func_808358F0).
// - Marking every held draw as loaded (unk_860 positive) kept a draw begun unloaded from ever nocking a
//   shot (func_808351D4, func_808353D8), so the bow or slingshot fired empty.
//
// With the control unbound nothing here touches anything. Called from the patched Play_Main
// (harness_warp.c) before the update reads the frame's input.
#include "patches.h"

#include "array_count.h"
#include "controller.h"
#include "pause.h"
#include "play_state.h"
#include "player.h"

// The program's side (src/game/recomp_api.cpp, main/input.h): bit 0 while the binding is held, bit 1
// on the frame it is pressed, bit 2 while it is bound at all. A hold that began while a menu held the
// game is not reported until it is let go.
DECLARE_FUNC(u32, recomp_fire_aim, void);
#define FIRE_HELD 1
#define FIRE_PRESSED 2
#define FIRE_BOUND 4

// The buttons the player's items are used from, by Player.heldItemButton (z_player.c, sItemButtons).
static const u16 sFireItemButtons[] = { BTN_B, BTN_CLEFT, BTN_CDOWN, BTN_CRIGHT };

// An aimable item in Link's hand: the bow, the slingshot or a hookshot (each sets PLAYER_STATE1_3 as it
// comes out), or the boomerang. Its button does something from here on, so the control does too.
static s32 FireAim_ItemInHand(Player* player) {
    return (player->stateFlags1 & (PLAYER_STATE1_3 | PLAYER_STATE1_USING_BOOMERANG)) != 0;
}

void FireAim_Input(PlayState* play) {
    u32 fire = recomp_fire_aim();
    Player* player;
    Input* input;
    u16 button;

    if (((fire & FIRE_BOUND) == 0) || (play->pauseCtx.state != PAUSE_STATE_OFF) ||
        (play->msgCtx.msgMode != MSGMODE_NONE)) {
        return;
    }
    player = GET_PLAYER(play);
    if ((player == NULL) || (player->heldItemButton < 0) ||
        (player->heldItemButton >= ARRAY_COUNT(sFireItemButtons))) {
        return;
    }
    if (!FireAim_ItemInHand(player)) {
        return;
    }
    button = sFireItemButtons[player->heldItemButton];
    input = &play->state.input[0];

    if (fire & FIRE_HELD) {
        input->cur.button |= button;
    }
    if (fire & FIRE_PRESSED) {
        input->press.button |= button;
    }
}
