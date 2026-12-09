#pragma once
#include "imgui.h"
#include "ui/Theme.h"

namespace gui {
    struct Host {
        void (*close)()        = nullptr;
        void (*minimize)()     = nullptr;
        ImTextureID logo       = ImTextureID_Invalid;
        float       logoAspect = 1.0f;
    };

    void Init(const Host& host, float dpiScale, const theme::Fonts& fonts);

    void Render();
    bool IsDragArea(float x, float y);
    bool ConfirmClose();
}
