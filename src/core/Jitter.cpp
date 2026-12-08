#include "core/Jitter.h"

#include <cmath>

#include "platform/Platform.h"

void Jitter::Step(float strength, std::mt19937& rng) {
    std::uniform_real_distribution<float> dist(-strength, strength);
    const int                             tx = static_cast<int>(std::lround(dist(rng)));
    const int                             ty = static_cast<int>(std::lround(dist(rng)));
    Move(tx - x_, ty - y_);
    x_ = tx;
    y_ = ty;
}

void Jitter::Reset() {
    Move(-x_, -y_);
    x_ = y_ = 0;
}

void Jitter::Move(int dx, int dy) {
    if (dx == 0 && dy == 0) return;
    platform::MoveCursorBy(dx, dy);
}
