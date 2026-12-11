// Steering wheel on the PC (ps2run --window): an SDL joystick becomes the PS2's USB Logitech
// Driving Force Pro (runtime iop/usb.cpp), and the game's force commands are played through SDL's
// haptic API (DirectInput on Windows, evdev force feedback on Linux).
// Settings come from the launcher (GT4PC_WHEEL*, see launcher/settings.cpp).
#pragma once

#include <SDL.h>

namespace desktop_wheel {

// SDL must be initialised with JOYSTICK | HAPTIC. Call open() once and on SDL_JOYDEVICEADDED.
void open();
// True when the joystick at this device index is (or will be used as) the wheel: the gamepad code
// must not also open it as a pad.
bool claims(int device_index);
// Once per frame: input -> DFP report, game force commands -> wheel.
void poll();
void on_removed(SDL_JoystickID id);
void close();
// Size of the current game force (0..1) for the HF8 road / impact effects.
float force_activity();

}  // namespace desktop_wheel
