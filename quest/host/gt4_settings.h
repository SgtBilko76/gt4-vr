#pragma once

// Player settings from the VR menu's Settings page (owner 2026-11-10): screen distance and size of the
// curved screen, 3D strength of the VR view, swapped triggers / grips. Stored in <data dir>/settings.txt (KEY=VALUE lines), read
// at start, written on every change. Thread-safe: the XR thread reads, the menu writes.
#include <string>

namespace gt4::settings {

struct Values {
    float screen_distance_m = 3.0f;  // curved / flat screen distance
    int screen_size_pct = 100;       // screen width in % of the default width
    int stereo_pct = 100;            // 3D strength in the VR race view: 100 = true scale, 0 = flat
    bool swap_triggers = false;      // false: right trigger throttle, left trigger brake
    bool swap_grips = false;         // false: right grip shift up, left grip shift down
    // Steering wheel (G920), VR menu > Settings > Steering (owner 2026-11-26):
    bool p1_wheel = false;           // false: player 1 = Quest controller, true: player 1 = wheel
    bool wheel_ffb = true;           // force feedback (centring spring in wheel mode, game FFB in DFP mode)
    int wheel_spring_pct = 30;       // force feedback / centring spring strength, 0..100 %
    bool wheel_pedal_swap = false;   // false: right pedal = throttle, left = brake
    int wheel_range = 270;           // wheel rotation in degrees: 270 (fast) or 450 (precise)
};

constexpr float kMinDistanceM = 1.5f, kMaxDistanceM = 8.0f, kDistanceStepM = 0.25f;
constexpr int kMinSizePct = 50, kMaxSizePct = 200, kSizeStepPct = 5;
constexpr int kMinStereoPct = 0, kMaxStereoPct = 200, kStereoStepPct = 10;
constexpr int kMinSpringPct = 0, kMaxSpringPct = 100, kSpringStepPct = 10;

void load(const std::string &path);  // also remembers the path for save()
Values get();
void set(const Values &v);           // clamps, stores, writes the file
unsigned version();                  // bumped by every set(): readers re-apply when it changes

}  // namespace gt4::settings
