<p align="center">
  <img src="assets/logo.png" alt="JAAJ Clicker" width="280">
</p>

<p align="center"><b>English</b> · <a href="README.fr.md">Français</a></p>

<p align="center"><a href="https://github.com/wheezaa/JAAJ-Clicker/releases/latest"><b>Download the latest version</b></a></p>

# JAAJ Clicker

An autoclicker for Minecraft 1.7.10 and 1.8.9 PvP, on Windows, Linux and macOS. You hold the mouse button, it clicks at the CPS you set. It also removes the hit delay and clicks at 20 CPS right when your target can take damage again.

One program, nothing to install, no mod, any launcher.

<p align="center">
  <img src="assets/screenshots/clicker-en.png" alt="Left click and right click cards, each with its CPS range, a Combat summary and item filters" width="560">
</p>

## Start

1. Start Minecraft.
2. Start JAAJ Clicker:
   - Windows: `JAAJ-Clicker.exe`.
   - Linux: `jaaj-clicker`, after `chmod +x jaaj-clicker` the first time.
   - macOS: unzip `JAAJ-Clicker-macOS.zip`, then open `JAAJ Clicker.app`. The first time, allow it in System Settings, Privacy & Security, under Accessibility and Input Monitoring, then open it again.
3. Hold left or right click in game.

Your settings save to `config.ini`: in `%APPDATA%\JAAJ Clicker\` on Windows (Settings, Open folder takes you there), in `~/.config/jaaj-clicker/` on Linux, in `~/Library/Application Support/JAAJ Clicker/` on macOS.

## Clicking

Each mouse button has its own CPS range, with one decimal (20.5 works). Every click picks a CPS at random inside the range, and two clicks are never further apart than your min CPS allows, so the min is a real floor and you never leave a gap.

No Hit Delay is always on: in 1.8 a missed click blocks the next one for half a second, and the clicker cancels that wait.

Sprint reset (in the Combat tab, needs the game link) W-taps for you after each hit that lands: it lets go of forward, so your next hit knocks back more. You set the delay after the hit, the duration (Auto gives the key back as soon as the player is far enough, so you keep your reach) and how often it happens. It always lets go long enough for the sprint to count again, and it starts sprinting again for you.

Jump reset (also in Combat) jumps the tick you get hit, while you sprint at the player you aim at. The sprint jump pushes you forward and cancels part of the knockback, so you stay close and can hit back first. A chance setting lets you skip some.

Strike back (also in Combat) clicks at 20 CPS for a moment each time you get hit, as long as you aim at the player. While you sprint, every click that reaches them slows you down, so it also cuts the knockback you just took. The rest of the time you keep your own range.

To type an exact value, click the number next to a slider.

## Hit reset

In 1.8, a player you hit can't take damage again for 10 ticks, 500 ms. Hit reset (in the Combat tab, needs the game link) clicks at 20 CPS or more right when that time ends and until your next hit lands, so you hit first.

It aims with your latency: your ping from the tab list at first, then the one measured on your hits, after three of them. Nothing to set: the window starts a bit early, so a ping that is off by a few dozen ms changes nothing.

<p align="center">
  <img src="assets/screenshots/spikes-en.png" alt="Combat page: Hit reset, then Sprint reset and Jump reset" width="560">
</p>

## Spikes

Spikes are short bursts of faster left clicks, placed where they count. Light, Combo and Aggressive are ready to use.

A burst can start:

- at random every few seconds, or only while you aim at a player (Random)
- when your crosshair lands on a player (Opener)
- right after you get hit (Counter)

Fine-tune sets the height, length, ramp, frequency and pause of the bursts.

## Items and menus

The clicker reads what you hold and which screen is open, through a small library it loads into the game.

Pick items on a column and it only clicks with one of them in hand: swords, axes or empty hand on the left, blocks, fishing rod or projectiles on the right. With a fishing rod, right click runs at 4 CPS: one cast and one pull every 500 ms. Right click never fires with a bow, food, a potion, a bucket or an ender pearl in hand, so nothing gets wasted.

In inventories and chests, left click can keep going at its own speed (Inventory). In the chat and the pause menu, it always stops. With Break blocks on, aiming at a block holds the click so you mine normally. Jitter adds small random aim moves while you click. These three are under More, in the left click card.

## Arena and profiles

<p align="center">
  <img src="assets/screenshots/arena-en.png" alt="Arena page: a click test graph with bursts and hits, next to the fight stats" width="560">
</p>

Hold a button on the click test to see your clicks against a simulated player: CPS line, bursts in orange, hits in green. Fight stats count your real fights in Minecraft: hits, hit rate, time between hits, best combo and latency.

A profile keeps all your click settings under a name. Switch from the menu at the top or with a key. Share gives you a code, and a friend pastes it in Import to get the same settings. One key turns each click on or off, another moves to the next profile. The app is in English and French.

## Questions

**My antivirus flags it.**
The clicker loads a small library into the game, and some antiviruses don't like that.

**The dot at the top isn't green.**
The clicker needs Minecraft 1.7.10 or 1.8.9 with 64-bit Java. Click the dot to see what's missing. On Linux, a launcher installed as a Flatpak or a Snap keeps the game in a sandbox the clicker can't reach.

**How do I update?**
When a new version is out, an "Update" button shows up at the top. Click it, then Update: the clicker downloads the new version, checks it and restarts on its own, and your settings stay. Restart Minecraft afterwards. If you're on 3.0.0 or older, download the new version here once by hand.

**Something is off after an update.**
Restart Minecraft so it loads the new library.

**It doesn't react on Linux.**
The clicker needs an X11 session, or XWayland under Wayland. Minecraft 1.8.9 runs through XWayland anyway.

**macOS won't open it.**
The app isn't signed by Apple. In System Settings, Privacy & Security, click Open Anyway.

**Where can I use it?**
Anywhere, at your own risk.

<details>
<summary><b>Build it yourself</b></summary>

On Windows, you need Visual Studio 2022 Build Tools with the C++ workload.

```powershell
$cmake = "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
& $cmake -S . -B build -G "Visual Studio 17 2022" -A x64
& $cmake --build build --config Release
```

The program ends up in `build/Release/JAAJ Clicker.exe`.

On Linux, you need CMake, a C++20 compiler, SDL3 and the X11 headers (Xi, Xtst, Xfixes). Without SDL3 installed, CMake downloads and builds it.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

The program ends up in `build/jaaj-clicker`.

On macOS, you need the Xcode Command Line Tools and CMake. CMake downloads and builds SDL3.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

The app ends up in `build/JAAJ Clicker.app`.

</details>

## License

© wheezaa. All rights reserved.

The code and the logos (`assets/`, except `assets/fonts/`) are original work by the author. They may not be copied, modified or shared without permission.

Third-party code in `external/` keeps its own license:

- [Dear ImGui](https://github.com/ocornut/imgui): MIT
- [stb_image](https://github.com/nothings/stb): MIT or public domain
- [SDL3](https://github.com/libsdl-org/SDL), used on Linux and macOS: zlib
- JNI headers from OpenJDK 8: GPLv2 with the Classpath exception

The [Nunito](https://github.com/googlefonts/nunito) font in `assets/fonts/` is under the SIL Open Font License 1.1 (`assets/fonts/OFL.txt`).
