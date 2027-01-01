# JAAJ Clicker

Autoclicker for Minecraft 1.7.10 and 1.8.9, from any launcher, on Windows, Linux and macOS, for servers that allow autoclickers and hit delay fixes. The menu and the clicking are external: a standalone process sends clicks to the game window. The only part inside the game is the **payload**, a small library loaded into the game's Java process (a DLL injected into `javaw.exe` on Windows, a JVM agent loaded through the HotSpot attach API elsewhere). It removes the hit delay and reads game state.

## Stack

- C++20 and CMake. Windows: Win32, MSVC (Visual Studio 2022 Build Tools). Linux: GCC or Clang, Xlib with XInput2, XTest and XFixes (libXRes through `dlopen`). macOS: Objective-C++ (`src/platform/MacOS.mm`), AppKit, Quartz event taps, Carbon.
- UI: Dear ImGui **1.93 WIP** (vendored). Windows: Win32 + DirectX 11 backends. Linux and macOS: SDL3 + SDL_Renderer backends, from the same ImGui commit. SDL3 comes from the system, or from a pinned `FetchContent` tag linked statically when missing or when `JAAJ_BUNDLE_SDL` is on (default on macOS).
- Fonts (`assets/fonts/`, SIL OFL): Rubik for text, Jersey 10 for titles and numbers, embedded, with a system font as fallback.
- `external/jni/`: JNI headers from OpenJDK 8 (no JDK is installed). `jni_md.h` differs per platform (`win32/`, `unix/`), picked by the payload's include path.
- Windows: static CRT (`/MT`), one self-contained `.exe`; the payload DLL is built first and embedded as a resource. Exe, payload and ImGui use `/guard:cf`, both binaries link with `/CETCOMPAT`.
- Linux and macOS: `cmake/Embed.cmake` turns fonts and payload into `build/generated/Embedded.cpp`. The Linux payload links libstdc++ and libgcc statically and exports only `Agent_OnAttach`. The macOS payload is universal (arm64 + x86_64), because the Java that runs 1.8.9 often runs under Rosetta.

## Build

Windows (CMake is not on `PATH`):

```powershell
$cmake = "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
& $cmake -S . -B build -G "Visual Studio 17 2022" -A x64   # first time only
& $cmake --build build --config Release
```

Output: `build/Release/JAAJ Clicker.exe`, payload `build/payload/<Config>/JAAJPayload.dll`. **Zero warnings** (`/W4 /permissive-`).

If linking fails with `LNK1104`, the app is still running and locks the exe. Ask the user before closing it. To check compilation meanwhile, build into a scratch folder (`-B <scratch>\build`); the `MSB8029` warning there comes from `%TEMP%`, not the code.

Linux and macOS:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release   # first time only
cmake --build build
```

Output: `build/jaaj-clicker` or `build/JAAJ Clicker.app`. **Zero warnings** (`-Wall -Wextra`). Linux needs the X11, Xi, Xtst and Xfixes dev packages (SDL3 optional). macOS needs the Xcode Command Line Tools; deployment target macOS 11.

macOS code cannot be compiled on Windows or Linux: check it on a Mac or in CI before a release. `.github/workflows/build.yml` runs a `lint` job (`clang-format` and `clang-tidy` 19 from pip), builds the three platforms (Linux on Ubuntu 22.04 with static SDL3) and runs the tests, on pushes to `main`, `v*` tags, pull requests and by hand. On a tag, `lint` fails unless the tag matches `project(... VERSION)`, and an `attest` job adds build provenance attestations for the three assets. CI keeps the builds as run artifacts and never touches a release: attach them by hand.

## Layout

```
src/
  app/WinMain.cpp     Windows window (custom title bar), D3D11, ImGui loop, threads
  app/SdlMain.cpp     Linux and macOS window (SDL3), ImGui loop, single instance, threads
  platform/Platform.h Everything the portable code needs from the OS; Windows.cpp, Linux.cpp, MacOS.mm implement it
  platform/Tones.h    The key sounds (samples); SdlSound.cpp plays them on Linux and macOS
  core/State.*        Settings (mutex) and runtime atomics shared by threads
  core/Clicker.*      One thread per mouse button: what to click, hold on blocks, click test
  core/Rhythm.*       When the next click happens: CPS range, Spikes, Hit reset
  core/Combat.h       Fight data read by rhythm and trackers
  core/FightTracker.* Fight stats and latency
  core/SprintReset.*  W-tap requests
  core/Simulation.*   Simulated 1.8 opponent (Click test)
  core/Input.*        Held buttons, column and profile keys, key binding, key names, sounds
  core/Keys.h         Key codes (Windows virtual-key values, stored in the config)
  core/Profiles.*     User profiles and their server
  core/ProfileCode.*  Share codes
  core/Release.*, Sha256.*, Updater.*   Updater
  core/Target.*       Minecraft window detection, ObserveGame
  core/Jitter.*       Bounded aim jitter
  core/Timer.h        Clocks and high-resolution sleep
  core/Handle.h       RAII handles
  core/Items.h        Item ids and categories
  core/GameLink.*     Exe side of the payload
  core/GameLinkChannel.h  Shared memory layout used by exe and payload
  core/Injector.h     Loading the payload: InjectorWin32.cpp, InjectorPosix.cpp
  core/Resources.h    Embedded bytes: ResourcesWin32.cpp, ResourcesEmbedded.cpp
  payload/Session.*   Payload core (JNI); EntryWin32.cpp, EntryPosix.cpp are the entry points
  config/             config.ini: Config.*, Clicks.* (click settings, UpgradeDefaults), Ini.*
  ui/Gui.*            The whole UI; the host passes close and minimize through gui::Host
  ui/Pixels.h         Pixel art as text grids
  ui/Strings.*        Every UI text, English and French
  ui/Theme.*          Palette, sizes, fonts, ImGui style
resources/            app.rc, resource.h
cmake/                Embed.cmake, Info.plist.in
assets/               Logos and icons, fonts/, screenshots/ (README images, one per language)
tests/                Tests.cpp, and ClickerTests.cpp (the clicker against a fake game), run by ctest
external/             Third-party code. Do not modify.
```

## How it works

### Threads and platform

- Threads: UI, hooks (Windows low-level hooks, XI2 loop on Linux, CFRunLoop event tap on macOS), two `Clicker` threads, game link. They share `state::` atomics and `state::GetSettings()/SetSettings()/UpdateSettings()`.
- Portable code never includes OS headers for input, windows or processes: it goes through `platform/Platform.h`.
- Clicks go straight to the foreground game, never through the OS input queue, so the hooks do not see them and the physical button stays readable. Windows: `PostMessageW` to the Minecraft window (class `LWJGL` for 1.7 and 1.8). Linux: `XSendEvent` to the active window, when its process runs `java*` and maps an `lwjgl` file (LWJGL 2 sets no `_NET_WM_PID`, so the pid comes from XRes). macOS: `CGEventPostToPid` to the frontmost Java + LWJGL app, from a private source with a mark in `kCGEventSourceUserData`.
- **Injected input is ignored**: Windows drops `LLMHF_INJECTED`/`LLKHF_INJECTED`, Linux drops XTEST devices, macOS drops marked events and events from other processes. This keeps Jitter moves and other injected input away from held state and column keys. Keep this filter if you add input handling.
- macOS: an `NSProcessInfo` activity stops App Nap, clicker threads run at user-interactive QoS. The event tap needs Input Monitoring, posting needs Accessibility; while one is missing the app shows `inputFailed` and the user restarts it.
- Single instance: named mutex on Windows; elsewhere an `fcntl` lock on `instance.lock`, and a second copy sends `SIGUSR1` to the holder. A second copy only brings the first one forward.
- Linux and macOS window: borderless SDL3, X11 driver whenever `DISPLAY` is set (input and clicks are X11). It waits for events while hidden and caps at 250 frames per second.
- Window scale: the display scale, reduced in steps of 0.25 until 760 × 620 fits the work area (both apps). Windows also moves the window inside the work area.
- Windows: if Direct3D fails (present or resize, e.g. a driver reset), the device is dropped and recreated every 500 ms. `WM_ENDSESSION` saves the config.
- Hook watchdog (Windows): every second, if hooks missed input for more than 2 s (`GetLastInputInfo`), they are reinstalled. macOS re-enables a disabled event tap and releases the held state.

### Clicking

- No master switch. A column clicks while its checkbox is on, its physical button is held (hook state, cross-checked with `platform::PhysicalButtonDown` unless buttons are swapped) and Minecraft is in the foreground.
- Column keys toggle a checkbox and the profile key cycles profiles, only while Minecraft is in the foreground and in game, so typing elsewhere never toggles anything. With `[Interface] Sounds` on, each of these plays a short tone.
- **In game vs menu** (`ObserveGame`): the link's `currentScreen != null` when its state is live, else a cursor heuristic (hidden, blank or clipped cursor; detached cursor on macOS). Right clicks never fire in menus. Left clicks continue only with `Inventory` on, in a container (`GuiContainer` instance), while Shift is held (`platform::ShiftDown`), because at 20 CPS a plain click would pick an item up and put it back; chat and pause never click. Without a live link, every menu counts as a container.
- **Items** (`core/Items.h`): the payload publishes the held item id (`-1` unknown, `0` empty hand). Bit `i` of `leftItemMask`/`rightItemMask` is entry `i` of `kLeftCategories` (Swords, Axes, Hand) or `kRightCategories` (Blocks, Rod, Projectiles), so keep the list order stable (Buckets was bit 3, removed; `ReadMask` drops high bits). Mask 0 means any item. Without a live link the item is unknown, so a filtered column never clicks in game. The left filter does not apply in containers. To add a category, extend `items::Category`, `Categorize` and the column list.
- **Single-use items** (`items::IsSingleUse`: bow, buckets, ender pearl, potion, eye of ender, food): the right column never clicks them, spamming wastes them or cancels their use.
- **Range by situation** (`Clicker::PlanClicks`): containers use the left range without Spikes or Hit reset; a fishing rod clicks at a fixed 4 CPS (`kRodCps`: one cast and pull per 500 ms invulnerability, 250 ms of bobber flight). Spikes exist only on the left.
- **CPS limit** (`cpsLimit`, 5 to 30, default 30): nothing on the left column goes above it: range (min included), Spikes, Hit reset, containers. Under 30, `Clicker` also spaces every press from the last one (`TooSoon`); under 20, Strike back is off.
- **Break blocks** (`allowBreakingBlocks`, on by default, game link only): on a targeted block the game keeps the button down, so it mines, whatever the item filter says. `gameDown_` tracks what the game sees: one button down is posted only after a posted up or a menu (a screen releases every key in the game), never on top of the player's own press, which could break two instant blocks. Clicks resume on an entity or air. The physical release sends the real button up.
- **Jitter**: before each click, moves to a random offset within ±strength of the origin, with relative moves, and returns to the origin on stop.
- **Key codes**: the config stores Windows virtual-key codes; Linux and macOS map physical positions (US layout) to them, so a config moves between systems. Letter and punctuation names follow the current layout there.
- `Bind` refuses a key already bound (`state::bindRejected`, a toast names the action) and keeps waiting. A click outside a key chip cancels.
- **Timing**: absolute deadlines. Waits are sliced in 5 ms at most so a release stops quickly. Values have one decimal (`limits::Snap`).

### Rhythm (`core/Rhythm.*`, one per `Clicker`)

The goal is fight strength, not looking human, so there is no Humanize setting. `Next` records a click, draws a CPS at random in [min, max] and sets the interval (`1000 / cps`). `PullForward` is asked every loop, so Hit reset and Spikes can bring the next click earlier. An interval is never longer than `1000 / minCps`: the min is a real floor (in 1.8, gaps lose fights). `HoldMs` is a Gaussian around 42 % of the interval, clamped to [25 %, 60 %].

- **Spikes** (left, off by default): `spikeMinBoost`-`spikeMaxBoost` (1-10) added to the range max, capped by `cpsLimit`. A burst lasts 200-400 ms. It starts when the crosshair reaches a player after 500 ms or more off players, then after 1-3 s of aiming at one, never less than 400 ms after the previous one (constants in `Rhythm.cpp`). No burst without a live link.
- **Hit reset** (left, on by default, independent of Spikes). In 1.8 a hit player is invulnerable for 10 ticks (500 ms). Clicks keep the column range during that time: a pause was tried and rejected by the user, do not bring it back.
  - On a target hurt, a window opens 80 ms before `hurtAt + 500 - latency` and stays open until the next hurt or target change, so lag or a wrong latency never closes it early (tests: 60 ms too low, 120 ms too high). Inside it, clicks run at 20 CPS or more (or the limit). Latency is measured on real hits, so there is no manual timing.
  - **Strike back** (no toggle of its own, in the payload): for 350 ms after you are hurt, while the crosshair is on a player, the payload sets attack's `pressTime` to 1 whenever it is 0, so the game attacks once per client tick. A sprinting attack multiplies your speed by 0.6, which cuts the knockback you just took. Only then, because at 20 CPS it costs a third of your speed. The exe writes `strikeBack` each loop, and leaves it at 0 when `cpsLimit` is under 20, since these attacks do not go through the clicker and run once per tick (20 per second). Live CPS and Fight stats do not count them.
- **W-tap** (`sprintReset`, left, off by default): on a new hurt on the target, the exe writes a tap request (`RequestTap`): start now, end after 300 ms at most, capped at `hurtAt + 500 - latency - 100` so sprint restarts before the next hit. S-tap and block-hit are left to the player. The payload does the key work:
  - It clears forward's `pressed` and holds it while the target is closer than 2.8 blocks. **Every tap lasts until the client stopped sprinting** (two polls, 150 ms at most), because only a STOP then START sprint packet gives back the sprint knockback (0.9 instead of 0.4). Then the key gets its physical state again.
  - A tap starts only while forward is physically held, within 300 ms, in the foreground with no screen open. A hit taken gives forward back at once (Jump reset and Strike back need sprint); a tap that had not stopped sprint yet restarts 150 ms later.
  - A released forward key does not sprint again by itself, so after a tap the payload keeps `keyBindSprint` pressed for 1 s.
- **Jump reset** (`jumpReset`, left, off by default): the payload acts alone, because the jump must land in the first client tick after the hit. The exe writes `jumpReset` 1 or 0 each loop. In 1.8.9, packets are handled between ticks, so the payload waits for the knockback (on ground with `motionY` above 0.05, within 200 ms of the hurt); in 1.7.10 (no `NetworkPlayerInfo`) it jumps at once. Only if on ground, sprinting (or a W-tap ended less than 100 ms ago with forward held: the client sprints again in the same tick, before it jumps), aim on a player in the last second (a target just out of reach does not count as aimed), within 4.5 blocks, jump key not held. Jump is held 75 ms. The poll can miss the tick when packet and tick share a frame.
- **Combat data** (`CombatView`): the payload keeps the last aimed player for 3 s, detects hurts when `hurtTime` rises, writes the time (µs, same clock as the exe) then increments the counter with release order; the exe reads with acquire. Rhythm, FightTracker and SprintReset react to a change on the same `targetId`, each with its own `HurtWatch`.

### Stats, latency, test

- **Fight stats** (left only): hits (target hurt within 700 ms of an aimed click), time between hits (gaps under 1.5 s), best combo (reset when hurt or target changes). No hit rate.
- **Latency**: median of the last 15 measured hits once 3 exist (first click on a target not hurt for 600 ms to its hurt, samples in 15-500 ms), else the tab-list ping (capped at 500) when above 0, else 100 ms. No setting. Reset keeps the samples.
- **Measured CPS**: clicks posted during the last second, not clicks the game registered.
- **Click test**: while a button is held on the pad, `state::testing` makes that column run its rhythm against `FightSimulator` (50 ms server ticks, 500 ms invulnerability, hurt seen `latency / 2` later) without posting or moving. The pad reads `state::RecentClicks` and `RecentHits` (last 240) and shows the last burst (clicks under 600 ms apart). Still needs the physical button. Leaving the Arena page resets it.

### Profiles and share codes

- None exist by default. A profile stores the whole `Settings` plus an optional server. Live settings belong to the active profile: switching stores them first. `None` exists only while there is no profile. Deleting the active one selects the next (or previous); deleting the last keeps the live settings.
- Names: printable ASCII, 24 characters at most, unique ignoring case, 16 profiles at most. A UI-created one is `Profile N`, active, in rename mode.
- **Server**: the payload publishes the joined server's address; the game link thread calls `profiles::ActivateForServer` when the address changes. `CleanAddress` lowercases, drops spaces, `:25565` and trailing dots. A server belongs to one profile. It is stored in the config, never in share codes.
- The UI frame reads settings once; if the profile revision or live settings changed during the frame (a key), it does not write its copy back.
- **Share codes**: `JAAJ1-` + base64url of version, name, float settings as int16 tenths (20 slots in v1, 25 in v2-4, 26 in v5, the last is `cpsLimit`), uint16 flags, the two item masks, a retired byte in v2 only, FNV-1a 16-bit checksum. Current version 5. Removed settings keep their slots and flags, written as 0. Old flags still convert: height turns target slots into a boost, strike back turns Hit reset on, and v1-2 turn Hit reset on only with Spikes (flag 5 was Hit sync). `Decode` ignores surrounding spaces and prefix case, rejects bad checksum or length, clamps every value, sorts ranges, masks items. Import never activates a profile when one is active. If you add a setting, bump the version and keep decoding versions 1 to 5.
- No in-game messages: the clicker never writes into Minecraft's screen.

### Updater

No installer: the program replaces itself.

- Checks `api.github.com/repos/wheezaa/JAAJ-Clicker/releases/latest` at start, every 6 h (`[Interface] CheckUpdates`, default 1, global, never in profiles or share codes) and on "Check now", without token. Offered only if the asset from `platform::UpdateAssetName()` (`JAAJ-Clicker.exe`, `jaaj-clicker`, `JAAJ-Clicker-macOS.zip`) has a `sha256:` digest, at most 64 MB, and a URL under the repo's `releases/download/`. A failed check never hides an update already found.
- Downloads over HTTPS only (WinHTTP, `dlopen`ed libcurl, NSURLSession). Size and digest must match before anything on disk changes.
- Windows renames the running exe to `<exe>.old` and the new one into place, with rollback; Linux renames over the exe; macOS unzips with `ditto` and swaps the `.app`. The next start deletes leftovers.
- Restart: after shutdown, Windows releases the mutex then starts the new exe; elsewhere `execv`, so the lock moves without a race.
- Asset names and `vX.Y.Z` tags are what the updater reads: never rename them.
- On Windows, no Minecraft restart is needed after an update (tested). On Linux and macOS, not tested: tell players to restart Minecraft.

### Game link

- **Exe** (`GameLink.cpp`): every 500 ms, whatever the settings, loads the payload into each game process not yet loaded; retries a failure after 10 s. `injector::Result` is `Loaded`, `AccessDenied` (game run as administrator), `Java32Bit`, `Failed`; the last three set the status `AccessDenied`, `Java32Bit`, `InjectFailed` (the first two come from the Windows injector only). Other statuses: `Idle`, `Waiting`, `Active`, `Unsupported`.
- **Windows** (`InjectorWin32.cpp`): processes owning an `LWJGL` window without the mutex `Local\JAAJClicker_GameLink_<pid>`. The payload goes to `%TEMP%\JAAJ Clicker\JAAJPayload-<hash>.dll`, loaded with `CreateRemoteThread(LoadLibraryW)`. The file is opened `FILE_SHARE_READ` only, byte-compared (rewritten if different) and kept open until loaded, so it cannot be swapped. 64-bit Java only.
- **Linux and macOS** (`InjectorPosix.cpp`): `java*` processes with an `lwjgl` file. Marker: a write lock on `<cache>/link-<pid>.lock`. The payload is written mode 0700 via temp file and rename, rewritten when different. Attach like `jcmd`: check the JVM catches `SIGQUIT`, create `.attach_pid<pid>` in its temp folder (`/proc/<pid>/root/tmp` with the namespace pid on Linux), signal, wait 5 s for `.java_pid<pid>`, send `load`. `-XX:+DisableAttachMechanism`, Flatpak and Snap block it.
- **Payload** (`Session.cpp`): attaches as a daemon thread, gets the game class loader from the `Client thread` (works under LaunchWrapper). Fields are found by reflection through superclasses. `kKnownNames` tries Forge SRG, MCP, vanilla 1.8.9, then vanilla 1.7.10; SRG and MCP names are the same in 1.7.10 and 1.8.9, except the item of a stack: `theItem` in the MCP names Lunar 1.7 uses (`kOlderMcpStackItem`). 1.7.10 has no `NetworkPlayerInfo`, so its ping is 0. Traps: `playerInfo` is read on `AbstractClientPlayer` itself because a subclass field shadows the name; `posX`/`posZ` are read on `Entity` itself.
- Every 2 ms: sets the miss delay to 0 when it is 1 to 10 (No Hit Delay, always on; menus set 10000, never touched), and, when its process owns the foreground (Windows `GetForegroundWindow`; elsewhere the channel's `foregroundPid`), publishes the state. The server address is read every second.
- **Channel** (`Local\JAAJClicker_GameLink`, or `shm_open("/JAAJClicker_<uid>")`, recreated by the exe):
  - Exe to payload: `noHitDelay`, `unload`, `heartbeat`, `foregroundPid`, `tapFromUs`, `tapUntilUs`, `tap` (`None`, `ReleaseForward`; 2 and 3 are retired; `RequestTap` clears it, writes times, then sets it), `jumpReset`, `strikeBack`.
  - Payload to exe: status, `gamePid`, `inMenu`, `inContainer`, `heldItemId`, `lookingAtBlock`, `lookingAtPlayer`, target and self hurt data, `pingMs`, `stateTick`, `serverAddress` guarded by `serverRevision` (odd while writing).
  - Retired, kept so the layout does not move: `retiredNoticeSequence`, `retiredNotice`, `retiredTapRange`.
  - New fields always go at the end, so an older payload still loaded in a game leaves them at 0.
- `LiveState` trusts the state only if `gamePid` matches and `stateTick` is under 250 ms old. The payload stops when the exe exits or the heartbeat is older than 15 s: it unloads on Windows; a JVM agent cannot, so its thread ends and releases the lock. Restart Minecraft after changing the payload during development.

### Config

- `%APPDATA%\JAAJ Clicker\config.ini` (next to the exe only if `APPDATA` is missing; an old one next to the exe moves once, never over an existing file), `$XDG_CONFIG_HOME/jaaj-clicker/`, or `~/Library/Application Support/JAAJ Clicker/`. Cache (payload, locks): `%TEMP%\JAAJ Clicker`, `$XDG_CACHE_HOME/jaaj-clicker`, `~/Library/Caches/JAAJ Clicker`.
- Saving is automatic (on change after mouse release, and on exit). No Save button. Unknown sections and keys are kept, writes are atomic, a UTF-8 BOM is accepted. One decimal for CPS and jitter.
- `[Interface]`: `Language` (`en`/`fr`, else the system language), `CheckUpdates`, `Sounds` (default 1). `[Profiles]`: `Key`, `Active` (1-based, 0 = none). `[ProfileN]`: `Name`, `Server` (only if set), click keys prefixed `Left`/`Right`. The active profile (first if 0) replaces `[Left]`/`[Right]` at load.
- Old configs: keys of removed settings are ignored; `SpikeHeight=1`, `StrikeBack=1` and `SpikeHitSync` convert once. A config without `HitReset`/`AllowBreakingBlocks` reads them as off, except when everything is at old defaults (`UpgradeDefaults`). `config-old.ini` keeps a copy before removed Spikes keys are dropped.
- **Adding a setting**: field in `Settings` (bounds in `limits::`), read with clamping in `ReadClicks` and write in `WriteClicks` (both serve base and profiles; a global setting goes in `config::Load`/`Save`), widget in `Gui.cpp`, texts in both `Strings.cpp` tables, `ProfileCode.cpp` with a new code version. Key bindings are separate `state::` atomics, not in `Settings`.

## Conventions

- **Style is enforced by tools**, CI fails otherwise. `clang-format -i` on every file you touch (in `VC\Tools\Llvm\x64\bin`). `.clang-tidy`: warnings are errors. `PascalCase` types and functions, `camelCase` variables and members, private members end with `_`, constants start with `k`, file globals with `g_`, lowercase namespaces. Limits: 80 lines, 10 parameters, 4 nesting levels, cognitive complexity 25. Split by job, never only to be shorter.
- Local `clang-tidy`: scratch Ninja build with `-DCMAKE_EXPORT_COMPILE_COMMANDS=ON` from a developer prompt, then `clang-tidy -p <scratch build> <files>`. CI only lints Windows sources.
- LF, UTF-8 without BOM (`.editorconfig`), `/utf-8` on MSVC.
- **No comments in the code**, including CMake and `.rc`. Use clear names. `NOLINT` is a comment too: fix the code or change `.clang-tidy`.
- **English** for identifiers, code and docs. Every visible UI text is in `strings::Text` with a value in both tables, never a literal in `Gui.cpp` (numbers, units and language names excepted). Key names come from `input::KeyName`.
- Every UI pixel size goes through `S(x)`. Colors and sizes come from `theme::`, never literals in `Gui.cpp`. Text uses a `Type` (`Small`, `SmallStrong`, `Body`, `Strong` in Rubik; `Title`, `Large`, `Huge` in Jersey 10) through `FaceOf`; Rubik sizes are CSS pixels × `theme::kFontEm`.
- Pixel art stays on whole pixels: `g_pixel` is one art pixel (2 at 100 and 125 %, 3 at 150 %, 4 at 200 %). Edges, bevels, icons and Jersey 10 sizes (20 × art pixel) are multiples of it. Never draw art at another size.
- READMEs (`README.md`, `README.fr.md`) are for players: short, simple, no technical details, casual, "you"/"tu". Short paragraphs in a few sections (Clicking, Combat, Items and menus, Arena and profiles), lists only for real lists, no bold lead-ins, no slogans, facts and numbers instead of adjectives. A short Questions section, build steps folded in `<details>`. Keep both in sync and update them with every feature change. French uses the UI labels of `Strings.cpp`.
- Screenshots: from a scratch copy (see Testing), one per language: Clicker page with both columns on, Arena page after a click test (the user does the test, it needs a held button). Retake when the page changes. Turn columns on only while no Minecraft is running.
- Version: only `project(... VERSION)` in `CMakeLists.txt` (it gives `JAAJ_VERSION` and `app.rc`); the release tag `vX.Y.Z` must match, CI checks it. Assets: `JAAJ-Clicker.exe` (the exe renamed), `jaaj-clicker`, `JAAJ-Clicker-macOS.zip` holding `JAAJ Clicker.app`. Build Linux on an old distribution or CI to keep the glibc requirement low.

## ImGui 1.93 API notes

- `ImGui::PushFont(font, size)` requires a size; `0.0f` keeps the current one.
- Textures: `ImTextureRef(static_cast<ImTextureID>(reinterpret_cast<uintptr_t>(srv)))` for `Image`/`AddImage`.
- Glyphs load on demand, no ranges. Draw with `dl->AddText(font, pixelSize, ...)`, measure with `CalcTextSizeA`, baseline from `GetFontBaked(pixelSize)->Ascent`.
- `PathStroke(color, thickness, flags)`: thickness before flags since 1.92.8.
- `DrawText` is a Win32 macro: do not name a function `DrawText`.
- Modal popups use `WindowRounding` and `WindowBorderSize`, not the `Popup*` style values.

## UI spec (keep it minimal)

Fixed 760 × 620 window (`kClientWidth`/`kClientHeight` in both apps), no Windows title bar, each page scrolls in its own child. "One click, one heart": a warm dark inventory in flat pixel art, square corners, 1-art-pixel bevels, light top left on raised controls and bottom right on sunken ones. No Minecraft texture, font or character. Surfaces: `kPage`, `kPanel`, `kCard`, `kDeep`, `kRaised`. Three text roles. Teal (`kAccent`) marks what is on, the range and the primary button; red (`kHeart`) hits, the logo heart and delete; cream (`kText`) bars are spikes; amber (`kWarning`) notes needing the link and a key being bound; `kErrorText` errors. No Hit Delay has no widget.

- **Header** (60 px, the title bar): wordmark (heart flashes while clicking), "Saved" badge, update button (only once found: "Update X.Y.Z" or "Restart to update"), profile menu, minimize, close.
- **Tabs**: Clicker (clicks and fights), Arena (measures), Settings; the link status button on the same line (icon + label: linked, waiting, not supported, failed, administrator, 32-bit Java) opens a popover with the state and what to do.
- **Clicker page** (never scrolls): two equal cards then the combat bar.
  - Left: title, key cap, toggle; CPS range in large digits (click to type) with live CPS; status line (amber "Blocked by the item filter" without link); CPS bar with two thumbs; line of extras that are on; "More settings".
  - More settings replaces the left card: back, item buttons, then Break blocks, Inventory, Jitter (value and toggle) and CPS limit (value button only). The first two show "Needs the game link" when unlinked.
  - Right: same top, item buttons.
  - Combat: four hotbar slots (Hit reset, W-tap, Jump reset, Spikes), state shown by frame and "ON" (boost for Spikes); the box explains the hovered slot and holds the Spikes boost button, or the amber link note. Dimmed while left is off.
- **Words**: Minecraft PvP words in both languages (CPS, hit, KB, Hit reset, W-tap, Jump reset, Spikes, Jitter, Break blocks, combo), each with a plain one-line hint.
- **Arena**: Click test (bars per click, cream bursts, a heart per hit, dashed min and max; Average CPS, Clicks, In bursts, Hits) and Fight stats (Hits, Between hits, Best combo, latency, Reset; dimmed with an amber note when unlinked).
- **Settings**: Profiles (Import, New, import panel with error, empty state; rows showing name and linked server, with Share, Link to a server, Rename, Delete, unfolding in place) with the saving line and Open folder below; right column: Keys (with the Sounds toggle), Language, Updates.
- **Value dialog** (modal, 380 px): Min/Max or Value, allowed range, error, Cancel, Apply. Enter applies, Esc cancels, a click outside does nothing. Values snap to one decimal, ranges are sorted.
- **Update dialog** (modal, 460 px): version, current one, release notes (scroll past 180 px), Later and Update; progress bar; error with Try again; "Restarting…". No "restart Minecraft" line.
- **Toast** (bottom center, 2.6 s): key in use, profile imported or deleted, code copied, too many profiles, settings not saved (autosave does not retry the same state).

Widgets are hand-drawn with `Press` (an `InvisibleButton`): `Button`, `IconButton`, `Toggle`, `CpsBar`, `KeyCap`, `TextField`, `DialogButtons`, `FieldPanel`, `Notice`; surfaces `Panel`, `Card`, `Well`, `Inset`, `Raised` (anything pressable); art through `DrawArt`/`DrawIcon`; text through `PutText`, `PutLine`, `PutRight`, `PutCentered`, `FitText`, `WrapText`; `Veil` dims; `Slide` animates toggles in three steps.

**Window frame** (Windows): keeps `WS_CAPTION` for the DWM shadow and minimize animation, `WM_NCCALCSIZE` returns 0. `WM_NCHITTEST` returns `HTCAPTION` where `gui::IsDragArea` says: in the header, outside widget rects of the last frame, never with a popup open. `Press` records rects while `g_inHeader` is set, so header widgets must use `Press`. Double-click on the caption does nothing. SDL uses `gui::IsDragArea` too.

## Testing

`ctest --test-dir build -C Release --output-on-failure` (drop `-C Release` outside Windows); CI runs it on the three platforms. `JAAJTests` covers share codes (golden codes of versions 1 to 5), settings read and write, old keys and default upgrade, profiles and servers, latency, Hit reset (window, limit, latency errors), Spikes, W-tap end, config BOM and move, release parsing, version compare, SHA-256. `JAAJClickerTests` runs the real left `Clicker` against a fake game: Break blocks, the item filter, Inventory, a column that is off. When the code format changes on purpose, bump the version and keep the golden codes of versions 1 to 5 decoding.

Clicks can only be validated in Minecraft by the user.

UI checks:

- Do not overwrite the user's config: run a copy of the exe from a scratch folder with `APPDATA` pointing at a scratch folder. The single-instance mutex means the copy cannot start while the user's clicker runs.
- The copy links to any running Minecraft, including the user's, and clicks in it like the real app. Set every `Enabled`/`LeftEnabled`/`RightEnabled` key of the scratch `config.ini` to 0 before driving it.
- Never send global input, it steals the user's mouse. Start with `SW_SHOWNOACTIVATE` (`CreateProcess` + `STARTF_USESHOWWINDOW`), make it topmost with `SWP_NOACTIVATE` (occluded windows stop rendering), post `WM_MOUSEMOVE` and the button message back to back (a pause lets `WM_MOUSELEAVE` clear the hover), capture with `PrintWindow` (flag 2). The first click is often lost: click an empty area first. Posted `WM_CHAR` types in fields; key bindings cannot be tested this way (low-level hook).
- Or capture with `System.Drawing` (`DwmGetWindowAttribute` `DWMWA_EXTENDED_FRAME_BOUNDS`, `CopyFromScreen`). Close with `CloseMainWindow()` so the config is saved.

Game link check without the user:

- Start vanilla 1.8.9 offline with the launcher's `jre-legacy` `javaw.exe`: classpath and natives from `%APPDATA%\.minecraft\versions\1.8.9\1.8.9.json`, `--accessToken 0`, a scratch `--gameDir`. Read `Local\JAAJClicker_GameLink` (status 2 = Active) and the `JAAJPayload-*.dll` module. On the title screen in the foreground, `inMenu` is 1 and `heldItemId` -1. Item and block values need a world: the user checks them.
- Do not launch a test game while the user plays: it steals the foreground.
- Test instances often ignore `CloseMainWindow()`. Kill the `javaw` processes whose `--gameDir` is the scratch folder, never the user's.

Linux: use a private X server (`Xvfb :77 -screen 0 1280x800x24 -nolisten tcp`), game and a scratch copy with `DISPLAY=:77` and scratch `XDG_CONFIG_HOME`/`XDG_CACHE_HOME`. Without a window manager, give the game focus with `XSetInputFocus`; capture with `import -window root`; XTest clicks drive the UI but are ignored as clicker input, so held buttons and key bindings need a real mouse. Read the channel with `shm_open`: status 2, `gamePid` = `foregroundPid` = game. In a Flatpak VS Code, start processes with `host-spawn`. Kill Xvfb and the test game after.

## Known limits

- Players on 3.0.0 or older have no updater. Linux updates need libcurl and a writable program file; macOS needs a writable app folder (a translocated app fails with a message). Antivirus software may watch a self-replacing program or flag the injection.
- Without a live link: item filters block their column in game; Break blocks, Hit reset, W-tap, Jump reset, Spikes, No Hit Delay and server profiles do nothing; Fight stats stay at 0.
- Hit reset uses the ping (or 100 ms: 1.7.10, or a server reporting 0) until three hits are measured; the open window absorbs most of the error.
- A server profile is applied when the published address changes, so picking another profile by hand lasts until then.
- The Click test is an ideal opponent: it shows rhythm, not fight results.
- Jitter amplitude depends on Windows "Enhance pointer precision".
- Linux needs X11 or XWayland; under Wayland, keys and buttons are seen only while an X11 window has focus. Flatpak and Snap launchers block the game link, clicking still works. Held buttons, keys, Jitter and the in-game heuristic are checked by the user in game.
- macOS was written without a Mac: a beta. Check clicks, keys, game link and Jitter in game before a release. It needs Accessibility and Input Monitoring plus a restart, and is not signed or notarized.
- Checked by the user on 1.7.10 and 1.8.9 from their launchers; other versions are untested (the payload reports "not supported", only external clicking works).
