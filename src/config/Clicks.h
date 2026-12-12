#pragma once
#include <string>

#include "config/Ini.h"
#include "core/State.h"

namespace config {
    struct Place {
        std::string left;
        std::string right;
        std::string leftPrefix;
        std::string rightPrefix;
    };

    std::string ReadText(const Ini& ini, const std::string& section, const std::string& key);
    int         ReadInt(const Ini& ini, const std::string& section, const std::string& key, int def, int lo, int hi);
    bool        ReadBool(const Ini& ini, const std::string& section, const std::string& key, bool def);
    void        WriteText(Ini& ini, const std::string& section, const std::string& key, std::string value);
    void        WriteInt(Ini& ini, const std::string& section, const std::string& key, int value);

    Settings ReadClicks(const Ini& ini, const Place& at, const Settings& defaults);
    Settings UpgradeDefaults(const Ini& ini, const Place& at, const Settings& s);
    void     WriteClicks(Ini& ini, const Place& at, const Settings& s);
}
