#pragma once
#include <cstdint>
#include <random>

#include "core/State.h"
#include "core/Target.h"

class SprintReset {
public:
    void Observe(const Settings& s, const GameView& view, bool fighting, std::mt19937& rng);

private:
    bool     synced_      = false;
    int      targetId_    = -1;
    uint32_t targetHurts_ = 0;
};
