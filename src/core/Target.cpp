#include "core/Target.h"

#include "core/GameLink.h"

GameView ObserveGame(const platform::GameWindow& minecraft) {
    if (const auto live = gamelink::LiveState(minecraft)) {
        GameView view;
        view.inGame         = !live->inMenu;
        view.inContainer    = live->inContainer;
        view.lookingAtBlock = !live->inMenu && live->lookingAtBlock;
        view.heldItemId     = live->heldItemId;
        view.live           = true;
        view.combat         = {!live->inMenu && live->lookingAtPlayer,
                               live->targetId,
                               live->targetHurts,
                               live->targetHurtAtMs,
                               live->selfHurts,
                               live->selfHurtAtMs,
                               live->pingMs};
        return view;
    }

    GameView view;
    view.inGame      = platform::CursorLooksInGame(minecraft);
    view.inContainer = !view.inGame;
    return view;
}
