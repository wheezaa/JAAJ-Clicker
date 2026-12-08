#pragma once
#include <random>

class Jitter {
public:
    void Step(float strength, std::mt19937& rng);
    void Reset();

private:
    static void Move(int dx, int dy);
    int         x_ = 0;
    int         y_ = 0;
};
