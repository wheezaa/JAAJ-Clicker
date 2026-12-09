#pragma once
#include <cstdint>

struct CombatView {
    bool     onPlayer       = false;
    int      targetId       = -1;
    uint32_t targetHurts    = 0;
    double   targetHurtAtMs = 0.0;
    uint32_t selfHurts      = 0;
    double   selfHurtAtMs   = 0.0;
    double   pingMs         = 0.0;
};
