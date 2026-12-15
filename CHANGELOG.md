# 📜 Changelog

Everything done on the port, newest first. All dates are 2026.

## 15 Dec 2026

🏷️ **Repo structure established**

- Added README.md in the gt5-recomp style: badges, install guides, controls, LAN play, FAQ, credits.
- Added CHANGELOG.md, STATUS.md, MODDING.md, CONTRIBUTING.md.
- Banner image (GT4 cover art) added to docs/media/banner.png.
- Website planned: gt4.portroyale.online with downloads, installer, ranking table, server status.

## 14 Dec 2026

🏷️ **GT4 Retexture Mod v3.0.4 support planned**

- The HD texture pack (3.2 GB, by Hatersbby/GtafanWRLD/MrCassidyART) will be integrated as an optional add-on.
- Installer will patch the Spec II ISO with the textures (like GT5-Installer.bat).
- Users download the texture pack themselves (link to GTPlanet thread); we don't host the 3.2 GB.

## 13 Dec 2026

🎮 **Wheel support: Logitech G920/G925/G923, Thrustmaster, Fanatec**

- Any USB wheel with a steering axis (HID usage 0xb0) is detected and merged into the DualShock 2 pad.
- Logitech wheels get full force feedback via HID++; other wheels get basic FFB.
- Wheel settings page in the launcher: sensitivity, damping, force feedback strength.

🎮 **Vibration: HF8 haptic pad (Next Level Racing)**

- The launcher's Vibration page detects and configures the HF8 pad.
- Gamepad rumble works through SDL2's haptics API.

🔧 **Cockpit-view VR optimization**

- Full VR (stereo, head tracking) is only active when the camera is at cockpit view.
- This improves performance in full VR by avoiding the overhead when the game is in chase/hood view.

## 12 Dec 2026

🏷️ **v0.3.7-beta4**

- Quest APKs rebuilt: online.portroyale.gt4vr (Spec II) and online.portroyale.gt4hd (Online).
- 78 MB APK, ARM64, Android 10+, Vulkan renderer.
- Wheel support merged; FFB tested on Logitech G920.

## 11 Dec 2026

🔧 **VR menu scroll fix**

- The left stick now scrolls the VR menu (previously it was stuck).
- Wheel settings moved to their own section in the menu.

## 10 Dec 2026

🏷️ **v0.3.7-beta3**

- First VR menu with scroll support.
- Online lobby function restored in the VR menu.

## 9 Dec 2026

🔧 **Spec II online mode reverted**

- The Spec II online mode was reverted; focus is on the PCVR version of both Spec II and the normal Online variant.

## 8 Dec 2026

🏷️ **v0.3.7-beta2**

- Quest builds: online.portroyale.gt4vr (Spec II) and online.portroyale.gt4hd (Online).
- LAN play through the relay server works.

## 7 Dec 2026

🏷️ **v0.3.7-beta1**

- First PC VR build: Windows x64, Direct3D 12 / Vulkan.
- Wheel support: Logitech G920 tested, FFB works.

## 1 Dec 2026

🎮 **Initial Quest port**

- Gran Turismo 4 runs on Meta Quest 3 and Pico 4.
- Static recompilation: EE machine code translated to C++ and compiled to ARM64.
- GS bridge: PCSX2-based, renders to the headset through OpenXR.

## 15 Nov 2026

🏷️ **v0.1.0**

- First playable build: Gran Turismo 4 boots, plays, and saves on PC.
- Races run at roughly 45-58 fps on a fast desktop.
- Most modes work: Arcade, License Center, Special Events, Multi-LAN.