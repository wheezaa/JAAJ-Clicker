#include "config/Config.h"

#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

#include "config/Clicks.h"
#include "core/Profiles.h"
#include "core/State.h"
#include "platform/Platform.h"

namespace {
    using config::Ini;
    using config::Place;
    using config::ReadClicks;
    using config::ReadInt;
    using config::ReadText;
    using config::WriteClicks;
    using config::WriteInt;
    using config::WriteText;

    const Place kBasePlace{"Left", "Right", "", ""};

    std::string ProfileSection(int index) { return "Profile" + std::to_string(index + 1); }

    Place ProfilePlace(int index) {
        const std::string section = ProfileSection(index);
        return {section, section, "Left", "Right"};
    }

    std::string Printable(const std::string& text) {
        std::string clean;
        for (const char c : text) clean += static_cast<unsigned char>(c) < 0x80 ? c : '?';
        return clean;
    }

    void LoadProfiles(const Ini& ini) {
        const Settings                 defaults;
        std::vector<profiles::Profile> list;
        for (int i = 0; i < profiles::kMaxProfiles; ++i) {
            const std::string name = profiles::CleanName(Printable(ReadText(ini, ProfileSection(i), "Name")));
            if (name.empty()) break;
            list.push_back({name, ReadClicks(ini, ProfilePlace(i), defaults),
                            profiles::CleanAddress(ReadText(ini, ProfileSection(i), "Server"))});
        }
        const int active = ReadInt(ini, "Profiles", "Active", 0, 0, static_cast<int>(list.size())) - 1;
        profiles::Replace(std::move(list), active);
    }

    void KeepOldConfig(const Ini& ini) {
        if (!ini.Get("Left", "SpikeCooldown")) return;
        const std::filesystem::path path   = platform::ConfigPath();
        std::filesystem::path       backup = path;
        backup.replace_filename("config-old.ini");
        std::error_code error;
        std::filesystem::copy_file(path, backup, std::filesystem::copy_options::skip_existing, error);
    }

    Language ReadLanguage(const Ini& ini) {
        const std::string code = ReadText(ini, "Interface", "Language");
        if (code == "fr") return Language::French;
        if (code == "en") return Language::English;
        return platform::PrefersFrench() ? Language::French : Language::English;
    }

    void SaveProfiles(Ini& ini) {
        int                                  active = profiles::kNone;
        const std::vector<profiles::Profile> list   = profiles::Snapshot(active);

        WriteInt(ini, "Profiles", "Key", state::profileKey);
        WriteInt(ini, "Profiles", "Active", active + 1);
        for (int i = 0; i < profiles::kMaxProfiles; ++i) ini.RemoveSection(ProfileSection(i));
        for (int i = 0; i < static_cast<int>(list.size()); ++i) {
            WriteText(ini, ProfileSection(i), "Name", list[i].name);
            if (!list[i].server.empty()) WriteText(ini, ProfileSection(i), "Server", list[i].server);
            WriteClicks(ini, ProfilePlace(i), list[i].settings);
        }
    }
}

namespace config {
    void Load() {
        MoveFileIfMissing(platform::LegacyConfigPath(), platform::ConfigPath());
        const Ini ini(platform::ConfigPath());

        state::leftKey      = ReadInt(ini, "Left", "Key", 0, 0, 0xFE);
        state::rightKey     = ReadInt(ini, "Right", "Key", 0, 0, 0xFE);
        state::profileKey   = ReadInt(ini, "Profiles", "Key", 0, 0, 0xFE);
        state::language     = ReadLanguage(ini);
        state::checkUpdates = ReadBool(ini, "Interface", "CheckUpdates", true);
        state::sounds       = ReadBool(ini, "Interface", "Sounds", true);

        KeepOldConfig(ini);
        state::SetSettings(config::UpgradeDefaults(ini, kBasePlace, ReadClicks(ini, kBasePlace, Settings{})));
        LoadProfiles(ini);
    }

    bool Save() {
        Ini            ini(platform::ConfigPath());
        const Settings s = state::GetSettings();

        WriteInt(ini, "Left", "Key", state::leftKey);
        WriteInt(ini, "Right", "Key", state::rightKey);
        WriteText(ini, "Interface", "Language", state::language == Language::French ? "fr" : "en");
        WriteInt(ini, "Interface", "CheckUpdates", state::checkUpdates ? 1 : 0);
        WriteInt(ini, "Interface", "Sounds", state::sounds ? 1 : 0);
        WriteClicks(ini, kBasePlace, s);

        SaveProfiles(ini);
        return ini.Save();
    }
}
