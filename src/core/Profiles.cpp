#include "core/Profiles.h"

#include <algorithm>
#include <cctype>
#include <mutex>
#include <string>
#include <string_view>

#include "config/Ini.h"

namespace {
    std::mutex                     g_mutex;
    std::vector<profiles::Profile> g_profiles;
    int                            g_active   = profiles::kNone;
    uint32_t                       g_revision = 0;

    bool IsValid(int index) { return index >= 0 && index < static_cast<int>(g_profiles.size()); }

    profiles::NameError CheckName(const std::string& name, int except) {
        if (name.empty()) return profiles::NameError::Empty;
        for (int i = 0; i < static_cast<int>(g_profiles.size()); ++i)
            if (i != except && config::SameName(g_profiles[i].name, name)) return profiles::NameError::Taken;
        return profiles::NameError::None;
    }

    void StoreLiveSettings() {
        if (IsValid(g_active)) g_profiles[g_active].settings = state::GetSettings();
    }

    std::string UniqueNameLocked(const std::string& base) {
        const auto taken = [](const std::string& name) {
            return std::ranges::any_of(g_profiles,
                                       [&](const profiles::Profile& p) { return config::SameName(p.name, name); });
        };
        if (!taken(base)) return base;
        for (int i = 2;; ++i) {
            const std::string suffix = " " + std::to_string(i);
            const std::string name   = base.substr(0, profiles::kMaxNameLength - suffix.size()) + suffix;
            if (!taken(name)) return name;
        }
    }

    void SwitchTo(int index) {
        StoreLiveSettings();
        g_active = index;
        ++g_revision;
        state::SetSettings(g_profiles[index].settings);
    }
}

namespace profiles {
    std::string CleanAddress(const std::string& address) {
        constexpr std::string_view kDefaultPort = ":25565";
        std::string                clean;
        for (const char c : address)
            if (c > 0x20 && c <= 0x7E) clean += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (clean.ends_with(kDefaultPort)) clean.resize(clean.size() - kDefaultPort.size());
        while (clean.ends_with('.')) clean.pop_back();
        return clean;
    }

    std::string CleanName(const std::string& name) {
        std::string clean;
        for (const char c : name)
            if (c >= 0x20 && c <= 0x7E) clean += c;
        const size_t first = clean.find_first_not_of(' ');
        if (first == std::string::npos) return {};
        clean = clean.substr(first, clean.find_last_not_of(' ') - first + 1);
        if (clean.size() > kMaxNameLength) clean.resize(kMaxNameLength);
        return clean;
    }

    std::vector<std::string> Names() {
        const std::lock_guard    lock(g_mutex);
        std::vector<std::string> names;
        names.reserve(g_profiles.size());
        for (const Profile& p : g_profiles) names.push_back(p.name);
        return names;
    }

    int ActiveIndex() {
        const std::lock_guard lock(g_mutex);
        return g_active;
    }

    uint32_t Revision() {
        const std::lock_guard lock(g_mutex);
        return g_revision;
    }

    NameError Create(const std::string& name) {
        const std::string     clean = CleanName(name);
        const std::lock_guard lock(g_mutex);
        if (static_cast<int>(g_profiles.size()) >= kMaxProfiles) return NameError::TooMany;
        if (const NameError error = CheckName(clean, kNone); error != NameError::None) return error;
        StoreLiveSettings();
        g_profiles.push_back({clean, state::GetSettings(), {}});
        g_active = static_cast<int>(g_profiles.size()) - 1;
        ++g_revision;
        return NameError::None;
    }

    std::string UniqueName(const std::string& base) {
        const std::string     clean = CleanName(base);
        const std::lock_guard lock(g_mutex);
        return UniqueNameLocked(clean.empty() ? "Profile" : clean);
    }

    int Add(const std::string& name, const Settings& settings) {
        const std::string     clean = CleanName(name);
        const std::lock_guard lock(g_mutex);
        if (static_cast<int>(g_profiles.size()) >= kMaxProfiles) return kNone;
        g_profiles.push_back({UniqueNameLocked(clean.empty() ? "Imported" : clean), settings, {}});
        const int index = static_cast<int>(g_profiles.size()) - 1;
        ++g_revision;
        if (g_active == kNone) SwitchTo(index);
        return index;
    }

    NameError Rename(int index, const std::string& name) {
        const std::string     clean = CleanName(name);
        const std::lock_guard lock(g_mutex);
        if (!IsValid(index)) return NameError::Empty;
        if (const NameError error = CheckName(clean, index); error != NameError::None) return error;
        g_profiles[index].name = clean;
        ++g_revision;
        return NameError::None;
    }

    void Remove(int index) {
        const std::lock_guard lock(g_mutex);
        if (!IsValid(index)) return;
        const bool wasActive = g_active == index;
        g_profiles.erase(g_profiles.begin() + index);
        ++g_revision;
        if (g_active > index) --g_active;
        if (!wasActive) return;

        g_active = kNone;
        if (!g_profiles.empty()) SwitchTo(std::min(index, static_cast<int>(g_profiles.size()) - 1));
    }

    void Activate(int index) {
        const std::lock_guard lock(g_mutex);
        if (index != g_active && IsValid(index)) SwitchTo(index);
    }

    bool ActivateNext() {
        const std::lock_guard lock(g_mutex);
        if (g_profiles.empty()) return false;
        SwitchTo(IsValid(g_active) ? (g_active + 1) % static_cast<int>(g_profiles.size()) : 0);
        return true;
    }

    bool ActivateForServer(const std::string& address) {
        const std::string     clean = CleanAddress(address);
        const std::lock_guard lock(g_mutex);
        const auto found = std::ranges::find_if(g_profiles, [&](const Profile& p) { return p.server == clean; });
        if (clean.empty() || found == g_profiles.end()) return false;
        const int index = static_cast<int>(found - g_profiles.begin());
        if (index == g_active) return false;
        SwitchTo(index);
        return true;
    }

    void SetServer(int index, const std::string& address) {
        const std::string     clean = CleanAddress(address);
        const std::lock_guard lock(g_mutex);
        if (!IsValid(index)) return;
        for (Profile& p : g_profiles)
            if (p.server == clean) p.server.clear();
        g_profiles[index].server = clean;
        ++g_revision;
    }

    std::string Server(int index) {
        const std::lock_guard lock(g_mutex);
        return IsValid(index) ? g_profiles[index].server : std::string();
    }

    void Replace(std::vector<Profile> list, int active) {
        const std::lock_guard lock(g_mutex);
        g_profiles = std::move(list);
        g_active   = kNone;
        if (!g_profiles.empty()) SwitchTo(IsValid(active) ? active : 0);
        ++g_revision;
    }

    std::vector<Profile> Snapshot(int& active) {
        const std::lock_guard lock(g_mutex);
        StoreLiveSettings();
        active = g_active;
        return g_profiles;
    }
}
