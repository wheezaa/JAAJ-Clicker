#pragma once
#include <string>

namespace input {
    bool Start();
    void Stop();

    void OnKeyDown(int vk);
    void OnKeyUp(int vk);
    void OnButton(bool left, bool down);
    void ResetHeld();

    std::string KeyName(int vk);
}
