# 📋 Current state

*Last updated: 15 December 2026*

## 🟢 Playable

Gran Turismo 4 boots, plays and saves on PC and VR (Quest/Pico). Races run at roughly 45-58 fps on a fast desktop, and most modes of the game work. It's still a work in progress: see the known issues below, and please [report what you find](https://github.com/SgtBilko76/gt4-vr/issues/new/choose).

## 🏎️ Tested rig

| Part | |
|---|---|
| CPU | Intel Core i9-14900KF (8 performance + 16 efficient cores, 32 threads) |
| Graphics | NVIDIA GeForce RTX 4070 Ti SUPER, 16 GB (driver 616.56) |
| Memory | 32 GB DDR5-6000 |
| Storage | 1 TB NVMe SSD (the game and its shader cache live here) |
| System | Windows 11 Home (build 26200) |
| Monitor | 2560×1440 at 164 Hz; the game draws its 1080p mode (races at 1728×972), scaled to the window |
| Controller | DualSense over Bluetooth; Logitech G920 wheel |
| Game | USA **SCUS-97328** v2.00, no update; Spec II 1.10 mod |
| Port settings | `play.bat` as shipped (live D3D12 renderer, 2 extra SPU threads, pad works in the background) |

## 📊 Results on that rig

From a 10-minute session on 15 December 2026:

| | Frames per second |
|---|---|
| Races (3 cars, 16:9, 1080p) | 45-58 |
| Menus | 60 (vsync) |
| Loading (from SSD) | 3-8 seconds |

## 🟡 Known issues

- **Costa di Amalfi** track still has a black screen on load (investigating).
- **VR menu scroll** fixed on 11 Dec, but the Online Lobby function is not yet in the VR menu.
- **Linux builds** come later; the Windows PC version is the priority.
- **HD texture pack** (3.2 GB, GT4 Retexture Mod v3.0.4) support is planned but not yet integrated.

## 🔵 Planned

- Website: gt4.portroyale.online with downloads, installer, ranking table, server status.
- Installer: patches the Spec II ISO with the HD texture pack (like GT5-Installer.bat).
- Wheel settings page: sensitivity, damping, force feedback strength.
- HF8 haptic pad (Next Level Racing) integration.
- Linux PC builds (after Windows).
- Pico 4 builds (after Quest).

## 📝 Notes

- The port is based on [ps2-web-recomp](https://github.com/snuri00/ps2-web-recomp) by snuri00 (MIT).
- The graphics come from a PCSX2-based GS bridge and PCSX2 fork that are not part of this repository.
- No game data is included: players bring their own disc image.