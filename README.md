<p align="center">
  <img src="assets/logo.png" alt="JAAJ Clicker" width="275">
</p>

<p align="center"><b>English</b> · <a href="README.fr.md">Français</a></p>

<p align="center"><a href="https://github.com/wheezaa/JAAJ-Clicker/releases/latest"><b>Download the latest version</b></a></p>

# JAAJ Clicker

An autoclicker for Minecraft 1.7.10 and 1.8.9 PvP, on Windows, Linux and macOS. You hold the mouse button, it clicks at the CPS you set. It also removes the hit delay and clicks at 20 CPS right when your target can take damage again.

One program, nothing to install, no mod, any launcher.

<p align="center">
  <img src="assets/screenshots/clicker-en.png" alt="Left click and right click cards, each with its CPS range, above the four combat slots: Hit reset, W-tap, Jump reset and Spikes" width="560">
</p>

## Start

1. Start Minecraft.
2. Start JAAJ Clicker:
   - Windows: `JAAJ-Clicker.exe`.
   - Linux: `jaaj-clicker`, after `chmod +x jaaj-clicker` the first time.
   - macOS: unzip `JAAJ-Clicker-macOS.zip`, then open `JAAJ Clicker.app`. The first time, allow it in System Settings, Privacy & Security, under Accessibility and Input Monitoring, then open it again. macOS is a beta: nobody has tried it on a real Mac yet, so tell us how it goes.
3. Hold left or right click in game.

Your settings save to `config.ini`: in `%APPDATA%\JAAJ Clicker\` on Windows (Settings, Open folder takes you there), in `~/.config/jaaj-clicker/` on Linux, in `~/Library/Application Support/JAAJ Clicker/` on macOS.

## Clicking

Each mouse button has its own CPS range, with one decimal (20.5 works). Every click picks a CPS at random inside the range, and two clicks are never further apart than your min CPS allows, so the min is a real floor and you never leave a gap.

No Hit Delay is always on: in 1.8 a missed click blocks the next one for half a second, and the clicker cancels that wait.

To type an exact value, click the big digits above the bar.

## Combat

These four are the slots at the bottom of the Clicker page and need the game link. Hover a slot to see what it does, click it to turn it on or off. Hit reset is on from the start, you turn on the others when you want them.

In 1.8, a player you hit can't take damage again for 10 ticks, 500 ms. Hit reset clicks at 20 CPS or more right when that time ends and until your next hit lands, so you hit first. It does the same for a moment when you get hit while you aim at a player: if you sprint, every click that reaches them cuts the KB you just took. It can go above your CPS range, up to your CPS limit. It aims with your latency, measured on your own hits: nothing to set.

Some servers limit CPS. Set CPS limit under More settings, in the left click card, and nothing on left click goes above it, Hit reset and Spikes included.

W-tap restarts your sprint after each hit. The server only counts your sprint KB once, so a second hit in the same run pushes less. The clicker lets go of forward until your sprint has stopped, gives the key back once the player is far enough, and starts sprinting again for you. Just keep forward held.

Jump reset jumps the tick you get hit, when you sprint at the player you aim at. The jump pushes you toward them, so you take less KB and stay close.

Spikes are short bursts above your CPS range. You set how many CPS they add to your max: at 12 CPS, +5–7 gives bursts at 17 to 19. One starts when your crosshair lands on a player, then every 1 to 3 seconds while you stay on them.

## Items and menus

The clicker reads what you hold and which screen is open, through a small library it loads into the game.

Pick items on a column and it only clicks with one of them in hand: swords, axes or empty hand on the left, blocks, fishing rod or projectiles on the right. With a fishing rod, right click runs at 4 CPS: one cast and one pull every 500 ms. Right click never fires with a bow, food, a potion, a bucket or an ender pearl in hand, so nothing gets wasted.

With Break blocks on (it is from the start), aiming at a block holds the click, so you mine normally. With Inventory on, hold Shift and left click in an inventory or a chest to move items at the same CPS. Without Shift, a click there stays a normal click. In the chat and the pause menu, the clicker always stops. Jitter adds small random aim moves while you click. These three are under More settings, in the left click card, with the left click items and the CPS limit.

## Arena and profiles

<p align="center">
  <img src="assets/screenshots/arena-en.png" alt="Arena page: one bar per click and one heart per hit, next to the fight stats" width="560">
</p>

Hold a button on the click test to see your clicks against a simulated player: one bar per click, bursts in white, one heart per hit. Fight stats count your real fights in Minecraft: hits, time between hits, best combo and latency.

A profile keeps all your click settings under a name. Switch from the menu at the top or with a key. Share gives you a code, and a friend pastes it in Import to get the same settings. One key turns each click on or off, another moves to the next profile. You hear a short tone when they do, and you can turn Sounds off in Settings. The app is in English and French.

You can also link a profile to a server, on the Settings page: join it, then use the "Link to a server" button on the profile. It turns on by itself when you join that server from the server list or direct connect. The link stays on your PC, share codes don't include it.

## Questions

**My antivirus flags it.**
The clicker loads a small library into the game, and some antiviruses don't like that.

**It doesn't say "Game linked".**
The clicker needs Minecraft 1.7.10 or 1.8.9 with 64-bit Java. Start Minecraft and its launcher normally, not as administrator. Click the link status, at the top right, to see what's missing. On Linux, a launcher installed as a Flatpak or a Snap keeps the game in a sandbox the clicker can't reach.

**How do I update?**
When a new version is out, an "Update" button shows up at the top. Click it, then Update: the clicker downloads the new version, checks it and restarts on its own, and your settings stay. On Linux and macOS, restart Minecraft afterwards. If you're on 3.0.0 or older, download the new version here once by hand.

**Something is off after an update.**
Restart Minecraft.

**It doesn't react on Linux.**
The clicker needs an X11 session, or XWayland under Wayland. Minecraft 1.8.9 runs through XWayland anyway.

**macOS won't open it.**
The app isn't signed by Apple. In System Settings, Privacy & Security, click Open Anyway.

**Where can I use it?**
On servers that allow autoclickers. Check the rules of the server first.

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
- [SDL3](https://github.com/libsdl-org/SDL), used on Linux and macOS: zlib
- JNI headers from OpenJDK 8: GPLv2 with the Classpath exception

The [Rubik](https://github.com/googlefonts/rubik) (`OFL-Rubik.txt`) and [Jersey 10](https://github.com/scfried/soft-type-jersey) (`OFL-Jersey10.txt`) fonts in `assets/fonts/` are under the SIL Open Font License 1.1.
