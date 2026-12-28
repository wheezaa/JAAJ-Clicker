#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <fcntl.h>
#include <signal.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlrenderer3.h"

#include "config/Config.h"
#include "core/Clicker.h"
#include "core/GameLink.h"
#include "core/Handle.h"
#include "core/Input.h"
#include "core/State.h"
#include "core/Updater.h"
#include "platform/Platform.h"
#include "ui/Gui.h"
#include "ui/Pixels.h"
#include "ui/Strings.h"
#include "ui/Theme.h"

namespace {
    constexpr const char* kWindowTitle   = "JAAJ Clicker";
    constexpr const char* kAppIdentifier = "io.github.wheezaa.JAAJClicker";
    constexpr int         kClientWidth   = 760;
    constexpr int         kClientHeight  = 620;
    constexpr Uint64      kMinFrameNs    = 4'000'000;
    constexpr Sint32      kIdleWaitMs    = 100;

    SDL_Window*       g_window = nullptr;
    std::atomic<bool> g_raiseRequested{false};

    void OnRaiseSignal(int) { g_raiseRequested = true; }

    bool InstallRaiseHandler() {
        struct sigaction action{};
        action.sa_handler = OnRaiseSignal;
        action.sa_flags   = SA_RESTART;
        sigemptyset(&action.sa_mask);
        return sigaction(SIGUSR1, &action, nullptr) == 0;
    }

    std::optional<UniqueFd> ClaimInstance() {
        const std::filesystem::path dir = platform::CacheDirectory();
        std::error_code             error;
        std::filesystem::create_directories(dir, error);
        const std::filesystem::path path = dir / "instance.lock";

        UniqueFd lock(open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600));
        if (!lock) return UniqueFd{};

        struct flock claim{};
        claim.l_type   = F_WRLCK;
        claim.l_whence = SEEK_SET;
        if (fcntl(lock.Get(), F_SETLK, &claim) == 0) return lock;

        struct flock holder{};
        holder.l_type   = F_WRLCK;
        holder.l_whence = SEEK_SET;
        if (fcntl(lock.Get(), F_GETLK, &holder) == 0 && holder.l_type != F_UNLCK && holder.l_pid > 0)
            kill(holder.l_pid, SIGUSR1);
        return std::nullopt;
    }

    bool StartVideo() {
#if defined(__linux__)
        if (std::getenv("DISPLAY")) {
            SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "x11");
            if (SDL_Init(SDL_INIT_VIDEO)) return true;
            SDL_ResetHint(SDL_HINT_VIDEO_DRIVER);
        }
#endif
        return SDL_Init(SDL_INIT_VIDEO);
    }

    float ContentScale() {
        const SDL_DisplayID display = SDL_GetPrimaryDisplay();
        const float         content = SDL_GetDisplayContentScale(display);
        const float         scale   = content > 0.0f ? content : 1.0f;
        SDL_Rect            usable{};
        if (!SDL_GetDisplayUsableBounds(display, &usable)) return scale;
        const float fit =
            std::min(static_cast<float>(usable.w) / kClientWidth, static_cast<float>(usable.h) / kClientHeight);
        return fit < scale ? std::floor(fit * 4.0f) / 4.0f : scale;
    }

    void RequestClose() {
        SDL_Event quit{};
        quit.type = SDL_EVENT_QUIT;
        SDL_PushEvent(&quit);
    }

    void MinimizeWindow() { SDL_MinimizeWindow(g_window); }

    SDL_HitTestResult HitTest(SDL_Window*, const SDL_Point* area, void*) {
        return gui::IsDragArea(static_cast<float>(area->x), static_cast<float>(area->y)) ? SDL_HITTEST_DRAGGABLE
                                                                                         : SDL_HITTEST_NORMAL;
    }

    void SetWindowIcon() {
#if !defined(__APPLE__)
        constexpr int kIconScale = 8;
        const int     side       = static_cast<int>(std::size(pixels::kSymbol)) * kIconScale;
        SDL_Surface*  surface    = SDL_CreateSurface(side, side, SDL_PIXELFORMAT_RGBA32);
        if (!surface) return;
        for (int y = 0; y < side; ++y) {
            const std::string_view row = pixels::kSymbol[y / kIconScale];
            for (int x = 0; x < side; ++x) {
                const ImVec4 color = pixels::Ink(row[x / kIconScale]);
                SDL_WriteSurfacePixelFloat(surface, x, y, color.x, color.y, color.z, color.w);
            }
        }
        SDL_SetWindowIcon(g_window, surface);
        SDL_DestroySurface(surface);
#endif
    }

    bool IsIdle() {
        return (SDL_GetWindowFlags(g_window) & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_OCCLUDED | SDL_WINDOW_HIDDEN)) != 0;
    }

    bool Handle(const SDL_Event& event) {
        ImGui_ImplSDL3_ProcessEvent(&event);
        const bool closing = event.type == SDL_EVENT_QUIT || (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED &&
                                                              event.window.windowID == SDL_GetWindowID(g_window));
        return !closing;
    }

    void RaiseIfRequested() {
        if (!g_raiseRequested.exchange(false)) return;
        SDL_RestoreWindow(g_window);
        SDL_RaiseWindow(g_window);
    }

    void Warn(const char* message) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, kWindowTitle, message, g_window);
    }
}

int main(int, char**) {
    if (!InstallRaiseHandler()) return 1;
    std::optional<UniqueFd> instance = ClaimInstance();
    if (!instance) return 0;

    platform::Initialize();
    config::Load();

    SDL_SetAppMetadata(kWindowTitle, JAAJ_VERSION, kAppIdentifier);
    if (!StartVideo()) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, kWindowTitle, SDL_GetError(), nullptr);
        return 1;
    }

    const float scale      = ContentScale();
    const int   width      = static_cast<int>(std::lround(kClientWidth * scale));
    const int   height     = static_cast<int>(std::lround(kClientHeight * scale));
    g_window               = SDL_CreateWindow(kWindowTitle, width, height,
                                              SDL_WINDOW_BORDERLESS | SDL_WINDOW_HIDDEN | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    SDL_Renderer* renderer = g_window ? SDL_CreateRenderer(g_window, nullptr) : nullptr;
    if (!renderer) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, kWindowTitle, SDL_GetError(), nullptr);
        if (g_window) SDL_DestroyWindow(g_window);
        SDL_Quit();
        return 1;
    }
    SDL_SetRenderVSync(renderer, 1);
    SDL_SetWindowPosition(g_window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
    SDL_SetWindowHitTest(g_window, HitTest, nullptr);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    const theme::Fonts fonts   = theme::Apply(scale);
    ImGui_ImplSDL3_InitForSDLRenderer(g_window, renderer);
    ImGui_ImplSDLRenderer3_Init(renderer);

    gui::Host host;
    host.close    = RequestClose;
    host.minimize = MinimizeWindow;
    SetWindowIcon();
    gui::Init(host, scale, fonts);

    SDL_ShowWindow(g_window);

    const bool inputReady = input::Start();
    if (!inputReady || platform::MissingPermissions()) Warn(strings::T().inputFailed);
    gamelink::Start();
    updater::Start();
    Clicker leftClicker(MouseButton::Left);
    Clicker rightClicker(MouseButton::Right);
    leftClicker.Start();
    rightClicker.Start();

    const ImVec4 bg = theme::kPage;

    for (bool running = true; running;) {
        const Uint64 frameStart = SDL_GetTicksNS();
        RaiseIfRequested();

        SDL_Event event;
        if (IsIdle()) {
            if (SDL_WaitEventTimeout(&event, kIdleWaitMs)) running = Handle(event);
            while (running && SDL_PollEvent(&event)) running = Handle(event);
            continue;
        }
        while (running && SDL_PollEvent(&event)) running = Handle(event);
        if (!running) break;

        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
        gui::Render();
        ImGui::Render();

        const ImGuiIO& io = ImGui::GetIO();
        SDL_SetRenderScale(renderer, io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
        SDL_SetRenderDrawColorFloat(renderer, bg.x, bg.y, bg.z, bg.w);
        SDL_RenderClear(renderer);
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
        SDL_RenderPresent(renderer);

        const Uint64 elapsed = SDL_GetTicksNS() - frameStart;
        if (elapsed < kMinFrameNs) SDL_DelayPrecise(kMinFrameNs - elapsed);
    }

    state::running = false;
    input::Stop();
    leftClicker.Stop();
    rightClicker.Stop();
    gamelink::Stop();
    updater::Stop();
    config::Save();

    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(g_window);
    SDL_Quit();
    if (updater::RestartRequested()) platform::Relaunch();
    return 0;
}
