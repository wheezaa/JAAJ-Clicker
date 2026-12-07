#pragma once
#include <cstdint>

#include "core/GameLinkChannel.h"
#include "core/Resources.h"

namespace injector {
    gamelink::Channel* OpenChannel();
    void               CloseChannel();

    bool IsLoaded(uint32_t pid);
    bool Inject(uint32_t pid, resources::Bytes payload);
}
