#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>

namespace gamelink {
    enum class Status : uint32_t { Idle, Waiting, Active, Unsupported, InjectFailed, AccessDenied, Java32Bit };
    enum class Tap : uint32_t { None, ReleaseForward };

    inline constexpr size_t kRetiredNoticeSize = 128;
    inline constexpr size_t kServerAddressSize = 128;

    struct Channel {
        std::atomic<uint32_t> noHitDelay;
        std::atomic<uint32_t> unload;
        std::atomic<uint32_t> status;
        std::atomic<uint64_t> heartbeat;

        std::atomic<uint32_t> gamePid;
        std::atomic<uint32_t> inMenu;
        std::atomic<uint32_t> inContainer;
        std::atomic<int32_t>  heldItemId;
        std::atomic<uint32_t> lookingAtBlock;
        std::atomic<uint64_t> stateTick;

        std::atomic<uint32_t> retiredNoticeSequence;
        char                  retiredNotice[kRetiredNoticeSize];

        std::atomic<uint32_t> lookingAtPlayer;
        std::atomic<int32_t>  targetId;
        std::atomic<uint32_t> targetHurts;
        std::atomic<uint64_t> targetHurtAtUs;
        std::atomic<uint32_t> selfHurts;
        std::atomic<uint64_t> selfHurtAtUs;

        std::atomic<uint32_t> foregroundPid;

        std::atomic<int32_t>  pingMs;
        std::atomic<uint64_t> tapFromUs;
        std::atomic<uint64_t> tapUntilUs;
        std::atomic<uint32_t> tap;
        std::atomic<uint32_t> retiredTapRange;
        std::atomic<uint32_t> jumpReset;
        std::atomic<uint32_t> strikeBack;

        std::atomic<uint32_t> serverRevision;
        std::atomic<char>     serverAddress[kServerAddressSize];
    };
    static_assert(std::atomic<uint32_t>::is_always_lock_free && std::atomic<uint64_t>::is_always_lock_free);

    inline constexpr uint64_t kHeartbeatTimeoutMs = 15000;
    inline constexpr int32_t  kUnknownItem        = -1;
    inline constexpr int32_t  kEmptyHand          = 0;
    inline constexpr int32_t  kNoTarget           = -1;

#ifdef _WIN32
    inline constexpr wchar_t kMappingName[] = L"Local\\JAAJClicker_GameLink";

    inline std::wstring MarkerName(uint32_t pid) { return L"Local\\JAAJClicker_GameLink_" + std::to_wstring(pid); }
#else
    inline std::string ChannelName(uint32_t uid) { return "/JAAJClicker_" + std::to_string(uid); }
#endif
}
