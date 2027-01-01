#include <atomic>
#include <chrono>
#include <cstdio>
#include <exception>
#include <mutex>
#include <optional>
#include <thread>

#include "core/Clicker.h"
#include "core/GameLink.h"
#include "core/State.h"
#include "platform/Platform.h"

namespace {
    constexpr int  kDiamondSword   = 276;
    constexpr int  kDiamondPickaxe = 278;
    constexpr auto kStep           = std::chrono::milliseconds(300);
    constexpr auto kPoll           = std::chrono::milliseconds(10);
    constexpr auto kPatience       = std::chrono::seconds(10);

    struct FakeGame {
        gamelink::GameState view{};
        bool                buttonDown = false;
        int                 presses    = 0;
    };

    std::mutex        g_mutex;
    FakeGame          g_game;
    std::atomic<bool> g_held{false};
    std::atomic<bool> g_shift{false};
    int               g_failures = 0;

    void Check(bool ok, const char* what) {
        if (ok) return;
        std::printf("FAIL: %s\n", what);
        ++g_failures;
    }

    void Hold(bool held) {
        const std::lock_guard lock(g_mutex);
        g_game.buttonDown = held;
        g_held            = held;
        state::leftHeld   = held;
    }

    void Show(int item, bool block, bool inventory = false) {
        const std::lock_guard lock(g_mutex);
        g_game.view.heldItemId     = item;
        g_game.view.lookingAtBlock = block;
        g_game.view.inMenu         = inventory;
        g_game.view.inContainer    = inventory;
        g_game.presses             = 0;
        if (inventory) g_game.buttonDown = false;
    }

    FakeGame After(std::chrono::milliseconds wait) {
        std::this_thread::sleep_for(wait);
        const std::lock_guard lock(g_mutex);
        return g_game;
    }

    bool KeepsClicking() {
        const auto deadline = std::chrono::steady_clock::now() + kPatience;
        while (std::chrono::steady_clock::now() < deadline)
            if (After(kPoll).presses >= 2) return true;
        return false;
    }

    void Release() {
        Hold(false);
        std::this_thread::sleep_for(kStep);
    }

    void AFreshPressOnABlockIsNotSentTwice() {
        Show(kDiamondPickaxe, true);
        Hold(true);
        const FakeGame game = After(kStep);
        Check(game.presses == 0 && game.buttonDown, "the player's own press mines");
        Release();
    }

    void ABlockHoldsTheClickAndAPlayerResumesIt() {
        Show(kDiamondSword, false);
        Hold(true);
        Check(KeepsClicking(), "clicks in the air");
        Show(kDiamondSword, true);
        std::this_thread::sleep_for(kStep);
        Show(kDiamondSword, true);
        const FakeGame mining = After(kStep);
        Check(mining.presses == 0 && mining.buttonDown, "a block keeps the button down");
        Show(kDiamondSword, false);
        Check(KeepsClicking(), "clicks again off the block");
        Release();
    }

    void AFilteredItemStillMines() {
        Settings s     = state::GetSettings();
        s.leftItemMask = 1;
        state::SetSettings(s);
        Show(kDiamondSword, false);
        Hold(true);
        Check(KeepsClicking(), "the sword clicks");
        Show(kDiamondPickaxe, false);
        std::this_thread::sleep_for(kStep);
        Show(kDiamondPickaxe, false);
        Check(After(kStep).presses == 0, "a filtered item does not click");
        Show(kDiamondPickaxe, true);
        const FakeGame mining = After(kStep);
        Check(mining.presses == 1 && mining.buttonDown, "a filtered item mines while the button stays held");
        Release();
        s.leftItemMask = 0;
        state::SetSettings(s);
    }

    void TheInventoryClicksThenMiningComesBack() {
        Settings s = state::GetSettings();
        Show(kDiamondPickaxe, false, true);
        Hold(true);
        Check(After(kStep).presses == 0, "nothing clicks in an inventory with Inventory off");
        Show(kDiamondPickaxe, true);
        const FakeGame mining = After(kStep);
        Check(mining.presses == 1 && mining.buttonDown, "a click held since the inventory mines");
        s.inventory = true;
        state::SetSettings(s);
        Show(kDiamondPickaxe, true, true);
        Check(After(kStep).presses == 0, "a click without Shift stays a single click in an inventory");
        g_shift = true;
        Check(KeepsClicking(), "Shift clicks in an inventory with Inventory on");
        g_shift = false;
        std::this_thread::sleep_for(kStep);
        Show(kDiamondPickaxe, true, true);
        Check(After(kStep).presses == 0, "letting Shift go stops the clicks");
        Release();
        s.inventory = false;
        state::SetSettings(s);
    }

    void ADisabledColumnSendsNothing() {
        Settings s    = state::GetSettings();
        s.leftEnabled = false;
        state::SetSettings(s);
        Show(kDiamondPickaxe, true, true);
        Hold(true);
        std::this_thread::sleep_for(kStep);
        Show(kDiamondPickaxe, true);
        Check(After(kStep).presses == 0, "a column that is off never presses");
        Release();
    }
}

namespace platform {
    GameWindow ForegroundGame() { return {1, 1}; }

    bool CursorLooksInGame(const GameWindow&) { return true; }

    void PostClick(const GameWindow&, bool, bool down) {
        const std::lock_guard lock(g_mutex);
        g_game.buttonDown = down;
        if (down) ++g_game.presses;
    }

    bool PhysicalButtonDown(bool) { return g_held; }

    bool ShiftDown() { return g_shift; }

    void MoveCursorBy(int, int) {}

    void PrioritizeCurrentThread() {}
}

namespace gamelink {
    std::optional<GameState> LiveState(const platform::GameWindow&) {
        const std::lock_guard lock(g_mutex);
        return g_game.view;
    }

    void RequestTap(double, double) {}

    void ArmJumpReset(bool) {}

    void ArmStrikeBack(bool) {}
}

int main() {
    try {
        Clicker clicker(MouseButton::Left);
        clicker.Start();
        AFreshPressOnABlockIsNotSentTwice();
        ABlockHoldsTheClickAndAPlayerResumesIt();
        AFilteredItemStillMines();
        TheInventoryClicksThenMiningComesBack();
        ADisabledColumnSendsNothing();
        clicker.Stop();
    } catch (const std::exception& error) {
        std::printf("FAIL: unexpected exception: %s\n", error.what());
        return 1;
    }
    if (g_failures == 0) std::printf("All tests passed\n");
    return g_failures == 0 ? 0 : 1;
}
