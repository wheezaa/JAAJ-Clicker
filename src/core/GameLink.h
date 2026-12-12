#pragma once
#include <optional>

#include "core/GameLinkChannel.h"
#include "platform/Platform.h"

namespace gamelink {
    struct GameState {
        bool     inMenu;
        bool     inContainer;
        int      heldItemId;
        bool     lookingAtBlock;
        bool     lookingAtPlayer;
        int      targetId;
        uint32_t targetHurts;
        double   targetHurtAtMs;
        uint32_t selfHurts;
        double   selfHurtAtMs;
        double   pingMs;
    };

    bool   Start();
    void   Stop();
    Status GetStatus();
    void   RequestTap(double fromMs, double untilMs, double rangeBlocks);
    void   ArmJumpReset(double chancePercent);
    void   ArmStrikeBack(bool armed);

    std::optional<GameState> LiveState(const platform::GameWindow& minecraft);
}
