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
#include <optional>
#include <string>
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
#include "ui/Logo.h"
#include "ui/Strings.h"
#include "ui/Theme.h"

namespace {
    constexpr const char* kWindowTitle   = "JAAJ Clicker";
    constexpr const char* kAppIdentifier = "io.github.wheezaa.JAAJClicker";
    constexpr int         kClientWidth   = 760;
    constexpr int         kClientHeight  = 620;
    constexpr int         kIconSize      = 128;
    constexpr float       kLogoHeight    = 40.0f;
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
        const float scale = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
        return scale > 0.0f ? scale : 1.0f;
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

    void SetWindowIcon(const logo::Image& image) {
        const logo::Image icon    = logo::Square(logo::Downscale(image, kIconSize));
        SDL_Surface*      surface = SDL_CreateSurfaceFrom(icon.width, icon.height, SDL_PIXELFORMAT_RGBA32,
                                                          const_cast<unsigned char*>(icon.rgba.data()), icon.width * 4);
        if (!surface) return;
        SDL_SetWindowIcon(g_window, surface);
        SDL_DestroySurface(surface);
    }

    SDL_Texture* CreateLogoTexture(SDL_Renderer* renderer, const logo::Image& image, float pixelHeight) {
        const int         height = std::clamp(static_cast<int>(std::lround(pixelHeight)), 1, image.height);
        const logo::Image small  = logo::Downscale(image, height);
        SDL_Texture*      texture =
            SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, small.width, small.height);
        if (!texture) return nullptr;
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_LINEAR);
        if (!SDL_UpdateTexture(texture, nullptr, small.rgba.data(), small.width * 4)) {
            SDL_DestroyTexture(texture);
            return nullptr;
        }
        return texture;
    }

    bool IsIdle() {
        return (SDL_GetWindowFlags(g_window) & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_OCCLUDED | SDL_WINDOW_HIDDEN)) != 0;
    }

    bool Handle(const SDL_Event& event) {
        ImGui_ImplSDL3_ProcessEvent(&event);
        const bool closing = event.type == SDL_EVENT_QUIT || (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED &&
                                                              event.window.windowID == SDL_GetWindowID(g_window));
        if (!closing) return true;
        if (gui::ConfirmClose()) return false;
        SDL_RestoreWindow(g_window);
        SDL_RaiseWindow(g_window);
        return true;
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
    host.close               = RequestClose;
    host.minimize            = MinimizeWindow;
    SDL_Texture* logoTexture = nullptr;
    if (const std::optional<logo::Image> image = logo::Decode()) {
        SetWindowIcon(*image);
        const float density = std::max(SDL_GetWindowPixelDensity(g_window), 1.0f);
        logoTexture         = CreateLogoTexture(renderer, *image, kLogoHeight * scale * density);
        host.logoAspect     = static_cast<float>(image->width) / static_cast<float>(image->height);
        if (logoTexture) host.logo = static_cast<ImTextureID>(reinterpret_cast<uintptr_t>(logoTexture));
    }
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
    gamelink::Stop();
    updater::Stop();
    leftClicker.Stop();
    rightClicker.Stop();
    if (state::autoSave) config::Save();

    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    if (logoTexture) SDL_DestroyTexture(logoTexture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(g_window);
    SDL_Quit();
    if (updater::RestartRequested()) platform::Relaunch();
    return 0;
}
