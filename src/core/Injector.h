#pragma once
#include <cstdint>

#include "core/GameLinkChannel.h"
#include "core/Resources.h"

namespace injector {
    gamelink::Channel* OpenChannel();
    void               CloseChannel();

    enum class Result { Loaded, AccessDenied, Java32Bit, Failed };

    bool   IsLoaded(uint32_t pid);
    Result Inject(uint32_t pid, resources::Bytes payload);
}
