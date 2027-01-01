#pragma once
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace platform {
    struct GameWindow {
        uint64_t handle = 0;
        uint32_t pid    = 0;

        explicit operator bool() const { return handle != 0; }
    };

    enum class Tone { On, Off, Profile };

    void Initialize();

    GameWindow ForegroundGame();
    bool       CursorLooksInGame(const GameWindow& game);
    void       PostClick(const GameWindow& game, bool left, bool down);
    bool       PhysicalButtonDown(bool left);
    bool       ShiftDown();
    void       MoveCursorBy(int dx, int dy);
    void       PrioritizeCurrentThread();

    std::vector<uint32_t> GameProcesses();

    bool StartInputHooks();
    void StopInputHooks();
    bool MissingPermissions();

    void PlayTone(Tone tone);

    std::string CharacterKeyLabel(int vk);
    std::string SystemKeyName(int vk);

    std::filesystem::path ConfigPath();
    std::filesystem::path LegacyConfigPath();
    std::filesystem::path CacheDirectory();
    void                  OpenFolder(const std::filesystem::path& folder);
    bool                  PrefersFrench();

    using Progress = std::function<bool(uint64_t received)>;

    std::optional<std::string> HttpGet(const std::string& url, uint64_t maxBytes, const Progress& progress);
    const char*                UpdateAssetName();
    bool                       InstallUpdate(const std::string& bytes);
    bool                       RemoveUpdateLeftovers();
    void                       Relaunch();
}
