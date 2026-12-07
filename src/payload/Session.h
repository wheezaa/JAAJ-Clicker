#pragma once
#include <cstdint>

#include "core/GameLinkChannel.h"

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#include "jni/jni.h"
#ifdef _MSC_VER
#pragma warning(pop)
#endif

namespace payload {
    JavaVM*  FindJavaVM();
    bool     OwnsForeground(const gamelink::Channel& channel);
    uint32_t ProcessId();

    void RunSession(gamelink::Channel& channel);
}
