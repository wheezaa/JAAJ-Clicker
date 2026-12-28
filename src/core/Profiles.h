#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "core/State.h"

namespace profiles {
    inline constexpr int    kNone          = -1;
    inline constexpr int    kMaxProfiles   = 16;
    inline constexpr size_t kMaxNameLength = 24;

    struct Profile {
        std::string name;
        Settings    settings;
        std::string server;
    };

    enum class NameError { None, Empty, Taken, TooMany };

    std::vector<std::string> Names();
    int                      ActiveIndex();
    uint32_t                 Revision();

    NameError   Create(const std::string& name);
    NameError   Rename(int index, const std::string& name);
    int         Add(const std::string& name, const Settings& settings);
    void        Remove(int index);
    void        Activate(int index);
    bool        ActivateNext();
    bool        ActivateForServer(const std::string& address);
    void        SetServer(int index, const std::string& address);
    std::string Server(int index);

    void                 Replace(std::vector<Profile> list, int active);
    std::vector<Profile> Snapshot(int& active);

    std::string CleanAddress(const std::string& address);
    std::string CleanName(const std::string& name);
    std::string UniqueName(const std::string& base);
}
