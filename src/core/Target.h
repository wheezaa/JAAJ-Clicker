#pragma once
#include "core/Combat.h"
#include "core/GameLinkChannel.h"
#include "platform/Platform.h"

struct GameView {
    bool       inGame         = false;
    bool       inContainer    = false;
    bool       lookingAtBlock = false;
    int        heldItemId     = gamelink::kUnknownItem;
    bool       live           = false;
    CombatView combat;
};

platform::GameWindow GetMinecraftWindow();

GameView ObserveGame(const platform::GameWindow& minecraft);

bool IsInGame(const platform::GameWindow& minecraft);

bool IsMinecraftMenuOpen();
