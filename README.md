<p align="center">
  <img src="docs/media/banner.png" alt="GT4 VR — Gran Turismo 4 for PC and VR" width="100%">
</p>

<p align="center">
  <a href="https://github.com/SgtBilko76/gt4-vr/releases"><img src="https://img.shields.io/github/v/release/SgtBilko76/gt4-vr?style=for-the-badge&color=34C759&label=version" alt="Newest version"></a>
  <img src="https://img.shields.io/badge/Windows_x64-Direct3D_12_/_Vulkan-5CC8FF?style=for-the-badge" alt="Windows x64">
  <img src="https://img.shields.io/badge/Linux_x64-Vulkan-5CC8FF?style=for-the-badge" alt="Linux x64">
  <img src="https://img.shields.io/badge/Quest_3-Standalone-5CC8FF?style=for-the-badge" alt="Meta Quest 3">
  <img src="https://img.shields.io/badge/Pico_4-Standalone-5CC8FF?style=for-the-badge" alt="Pico 4">
  <img src="https://img.shields.io/badge/license-MIT-E8312F?style=for-the-badge" alt="MIT license">
  <a href="https://discord.gg/yjPzAPBn6z"><img src="https://img.shields.io/badge/Discord-join-5865F2?style=for-the-badge&logo=discord&logoColor=white" alt="Discord"></a>
</p>
<p align="center">
  <a href="#install"><b>Install</b></a> ·
  <a href="#launcher"><b>Launcher</b></a> ·
  <a href="#updating"><b>Updating</b></a> ·
  <a href="#controls"><b>Controls</b></a> ·
  <a href="#lan-play"><b>LAN play</b></a> ·
  <a href="#faq"><b>FAQ</b></a> ·
  <a href="CHANGELOG.md"><b>Changelog</b></a> ·
  <a href="STATUS.md"><b>Status</b></a> ·
  <a href="MODDING.md"><b>Modding</b></a>
</p>

# GT4 VR

An unofficial PC and VR port of **Gran Turismo 4** (PS2), made by static recompilation: the game's
Emotion Engine machine code is translated to C++ and compiled for x64 (PC) or ARM64 (Quest/Pico), and
the PS2's graphics, sound, input and system calls are reimplemented. It runs on Windows, Meta Quest 3,
Pico 4, and — as a native Linux build — on Linux.

**You need your own GT4 disc.** Nothing from the game is in this repository: the port reads the game's
program from your own disc image. The USA release (SCUS-97328) and the Spec II 1.10 mod run; the Online
Public Beta (SCUS-97436) also works. See [Which copy of GT4](#which-copy-of-gt4).

The port is built on **[ps2-web-recomp](https://github.com/snuri00/ps2-web-recomp) by snuri00**
(MIT License), the PS2 static recompiler and runtime described below; its full history is kept in this
repository. The graphics come from a PCSX2-based GS bridge and PCSX2 fork that are not part of this
repository.

## Contents

- **Getting started:** [Install](#install) · [The launcher](#launcher) · [Updating](#updating) · [Controls](#controls) · [LAN play](#lan-play) · [VR view](#vr-view)
- **Help:** [Current state](STATUS.md) · [FAQ](#faq)
- **By hand:** [Requirements](#requirements) · [Which copy of GT4](#which-copy-of-gt4) · [Setup](#setup) · [Switches](#switches)
- **About:** [What this repository contains](#repo-contents) · [Modding](MODDING.md) · [Credits](#credits) · [License](#license)
- **More pages:** [Changelog](CHANGELOG.md) · [Status](STATUS.md) · [Contributing](CONTRIBUTING.md)

<a id="install"></a>

## Install

### Windows PC

1. Download the latest **GT4-SpecII-PC-windows-x64-\*.zip** from [Releases](https://github.com/SgtBilko76/gt4-vr/releases).
2. Unzip it somewhere you can write to (not "Program Files").
3. Copy your GT4 disc image (any name ending in `.iso`) into the folder.
4. Start `GT4Launcher.exe`.

The launcher reads the game's program from your disc image, checks it, and starts the game. No
installation, no extra DLLs.

### Meta Quest 3 / Pico 4

1. Enable developer mode on your headset.
2. Download the APK for your game version from [Releases](https://github.com/SgtBilko76/gt4-vr/releases):
   - **GT4 Spec II VR** (`online.portroyale.gt4vr`): the Spec II 1.10 mod.
   - **GT4 Online VR** (`online.portroyale.gt4hd`): GT4 USA v2.00 with online races.
3. Install with [SideQuest](https://sidequestvr.com/setup-howto) or `adb install -r GT4-SpecII-VR-0.3.7-beta5.apk`.
4. Copy your disc image (any name ending in `.iso`) to `/sdcard/GT4SpecII` (Spec II) or `/sdcard/GT4HD` (Online).
5. Start the app from *Library → Unknown Sources*.

### Linux PC

Linux builds come later. See [STATUS.md](STATUS.md) for the current state.

<a id="launcher"></a>

## The launcher

The Windows launcher (SDL2 + Dear ImGui) has eight pages:

- **Play** — pick your game version and disc image, start the game.
- **Display** — resolution, vsync, fullscreen.
- **VR** — stereo mode, IPD, lens separation.
- **Controls** — wheel, pad, keyboard; force feedback.
- **Vibration** — gamepad rumble, HF8 haptic pad (Next Level Racing).
- **Online** — relay server, product code, group (Multi-LAN).
- **Updates** — check for new versions, auto-update.
- **Help** — controls, FAQ, credits.

Settings are saved to `settings.bat` (Windows) and read on every start.

<a id="updating"></a>

## Updating

The launcher checks GitHub for new versions on startup. If a new version is available, it downloads and
installs it. You can also download the latest release manually from
[Releases](https://github.com/SgtBilko76/gt4-vr/releases).

<a id="controls"></a>

## Controls

### Wheel (Logitech G920/G925/G923, Thrustmaster, Fanatec)

The port detects any USB wheel with a steering axis (HID usage 0xb0). Logitech wheels get full force
feedback via HID++; other wheels get basic FFB through the standard HID class. The wheel is merged into
the DualShock 2 pad the game expects.

### Gamepad

- **Left stick** — steer; press — L1
- **Right stick** — d-pad; press — R1
- **Triggers** — throttle (right), brake (left)
- **Grips** — shift up (right), shift down (left)
- **Menu button** — tap: pause; hold: VR menu
- **Both sticks pressed** — VR / curved screen view

### Keyboard

- **Arrow keys / WASD** — steer, accelerate, brake
- **Space** — handbrake
- **Enter** — confirm
- **Escape** — back

<a id="lan-play"></a>

## LAN play

GT4's own Multi-LAN mode works through the port. Set the relay server and group in the launcher's
**Online** page:

- **Server:** `217.154.211.69,85.215.158.219` (the owner's relay; you can set your own)
- **Product:** `SPEC2V110` (Spec II) or the retail product code
- **Group:** the room name (e.g. `GT4LAN`)

Players in the same group meet in the game's Multi-LAN race lobby.

<a id="vr-view"></a>

## VR view

The game is shown on a large curved 3D screen. Once the race has started, press both sticks to switch to
the head-tracked VR view, so you can look into the corners and around the cockpit while you drive. The VR
view is only available while racing; menus, replays and the race start are shown on the curved screen.

<a id="faq"></a>

## FAQ

**Q: Which copy of GT4 do I need?**
A: The USA release (SCUS-97328) or the Spec II 1.10 mod. The Online Public Beta (SCUS-97436) also
works. PAL releases may work but are untested.

**Q: The game crashes on startup. What do I do?**
A: Check that your disc image is the right version. The launcher logs what it detects. If it crashes,
please [report it](https://github.com/SgtBilko76/gt4-vr/issues/new) with your CPU, graphics card, and
the game version.

**Q: Can I use a wheel?**
A: Yes. Any USB wheel with a steering axis works. Logitech wheels get full force feedback; other wheels
get basic FFB.

**Q: Does it work on Pico?**
A: Yes, Pico 4 is tested. Quest 2 / Pro / 3S are untested.

**Q: Can I add HD textures?**
A: Yes, see [MODDING.md](MODDING.md).

<a id="requirements"></a>

## Requirements

### Windows PC

- Windows 10 (1803 or newer) or Windows 11, 64-bit
- A CPU with AVX2 (any modern CPU from 2013 or newer)
- A GPU with Vulkan 1.2 or Direct3D 12 support
- 4 GB RAM minimum, 8 GB recommended
- Your own GT4 disc image

### Quest / Pico

- Meta Quest 3 or Pico 4 (both tested); Quest 2 / Pro / 3S untested
- Developer mode enabled
- Your own GT4 disc image, copied to the headset

<a id="which-copy-of-gt4"></a>

## Which copy of GT4

| Release | Serial | Works? | Notes |
|---|---|---|---|
| USA v2.00 | SCUS-97328 | ✅ | Online through Multi-LAN |
| Spec II 1.10 | (patched) | ✅ | Fan mod: new events, cars, better sounds |
| Online Public Beta | SCUS-97436 | ✅ | The beta that became v2.00 |
| Europe | SCES-97328 | ❓ | Untested |
| Asia | SLES-97328 | ❓ | Untested |

The Spec II mod is a fan patch that fixes and expands GT4 (new events and cars, better engine sounds,
more camera and HUD options). It comes as an xDelta patch: download it from the [Spec II mod
site](https://www.theadmiester.co.uk/specii/) and apply it to your own disc image of the US (NTSC)
*Gran Turismo 4 Online Public Beta* to create the Spec II ISO.

<a id="setup"></a>

## Setup (by hand)

You need git, CMake, Ninja, a C++20 compiler (clang is preferred), Python 3, and 7-Zip if your disc image
is in a `.7z`. Everything has been run on Linux on x86-64, and the scripts also build on macOS on Apple
silicon.

```bash
git clone https://github.com/SgtBilko76/gt4-vr.git
cd gt4-vr
# Quest APKs:
quest/tools/build_quest.sh gt4s   # Spec II
quest/tools/build_quest.sh gt4r   # Online
# Windows PC:
# see launcher/CMakeLists.txt and the windows-build.md reference
```

<a id="switches"></a>

## Switches

Environment variables and config.txt options:

| Variable | Default | What it does |
|---|---|---|
| `PS2_GT4_SPEC2LAN` | 0 | Inject the Multi-LAN menu entry (Spec II) |
| `PS2_GT4_NETFIX` | 0 | Fix the Spec II Multi-LAN hang (script bug) |
| `PS2_NET_SERVER` | — | Relay server(s), comma-separated |
| `PS2_NET_PRODUCT` | — | Product code (e.g. `SPEC2V110`) |
| `PS2_NET_GROUP` | — | Room name |
| `PS2_GT4_COCKPIT_MAX` | 1.5 | Cockpit-view detection radius (meters) |
| `debug.gt4vr.cockpit` | 1 | Cockpit auto-VR (0 = off) |
| `debug.gt4vr.autovr` | 1 | Auto-switch VR with cockpit view (0 = manual only) |

<a id="repo-contents"></a>

## What this repository contains

- `quest/` — the Quest/Pico Android app (SDL2 + OpenXR, ARM64)
- `launcher/` — the Windows/Linux launcher (SDL2 + Dear ImGui)
- `runtime/` — the PS2 runtime (EE, IOP, GS, SPU2)
- `generated/` — the recompiled game code (not tracked in git; built from your ISO)
- `games/` — game-specific probes and configs
- `bridge/` — the PCSX2-based GS bridge source (GPL-3.0)
- `scripts/` — build and port scripts

<a id="credits"></a>

## Credits

- **snuri00** — [ps2-web-recomp](https://github.com/snuri00/ps2-web-recomp), the PS2 static recompiler
  and runtime (MIT)
- **Hatersbby, GtafanWRLD, MrCassidyART** — [GT4 Retexture Mod v3.0](https://www.gtplanet.net/forum/threads/gran-turismo-4-retexture-mod-v3-0-4.408852/)
  (see [MODDING.md](MODDING.md))
- **TheAdmiester** — the Spec II mod

<a id="license"></a>

## Experimental GT3 bring-up

See [the GT3 bring-up notes](docs/gt3.md) for the focused runtime/tooling changes,
synthetic and game-backed checks, snapshot compatibility and current validation limits.
This is not a claim of complete GT3 compatibility.

## License

The code is MIT licensed (see [LICENSE](LICENSE)). The bridge/ directory is GPL-3.0. No game data is
included: you bring your own disc image.