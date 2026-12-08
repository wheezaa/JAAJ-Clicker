#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace platform {
    struct GameWindow {
        uint64_t handle = 0;
        uint32_t pid    = 0;

        explicit operator bool() const { return handle != 0; }
    };

    void Initialize();

    GameWindow ForegroundGame();
    bool       CursorLooksInGame(const GameWindow& game);
    void       PostClick(const GameWindow& game, bool left, bool down);
    bool       PhysicalButtonDown(bool left);
    void       MoveCursorBy(int dx, int dy);
    void       PrioritizeCurrentThread();

    std::vector<uint32_t> GameProcesses();

    bool StartInputHooks();
    void StopInputHooks();
    bool MissingPermissions();

    std::string CharacterKeyLabel(int vk);
    std::string SystemKeyName(int vk);

    std::filesystem::path ConfigPath();
    std::filesystem::path LegacyConfigPath();
    std::filesystem::path CacheDirectory();
    void                  OpenFolder(const std::filesystem::path& folder);
    bool                  PrefersFrench();
}
