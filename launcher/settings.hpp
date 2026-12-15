// Launcher settings: settings.ini next to the program, turned into ps2run arguments + environment.
#pragma once

#include <string>
#include <vector>

#include "platform.hpp"

namespace gt4l {

struct Settings {
    // Game
    std::string iso;
    std::string elf = "core.elf";
    std::string memcard1 = "memcards/card1.ps2";
    std::string memcard2 = "memcards/card2.ps2";

    // Display
    int window_mode = 0;   // 0 window, 1 full screen (borderless)
    int window_size = 0;   // index into kWindowSizes
    bool widescreen = true;
    int scale = 1;         // internal resolution x1..x3 (GPU renderer only)
    bool deinterlace = true;
    bool hide_flares = true;
    bool smooth = true;    // linear scaling of the picture

    // Upscaling (like GT5 recomp launcher: LD_AA, LD_RES_TARGET, etc.)
    std::string aa = "";           // anti-aliasing: "", "smaa", "dlss_q", "dlss_b", "dlss_p", "dlss_u", "dlaa", "fsr_aa", "fsr_q", "fsr_b", "fsr_p"
    std::string res_target = "";   // resolution target: "", "240", "360", "480", "540", "720", "1080", "1440", "2160"
    std::string fg_method = "";    // frame generation: "", "dlss", "fsr", "lsss"
    std::string fg_on = "";        // frame generation on/off: "", "0", "1", "2", "fsr", "dlss"
    std::string fg_mult = "";      // frame generation multiplier: "", "2", "3", "4"
    std::string fill = "";         // fill rate: "", "off", "on"

    // Textures: 0 = the game's own (standard), 1 = HD texture pack (when installed)
    int textures = 0;

    // VR
    bool vr = false;
    int vr_view = 0;              // 0 curved 3D screen, 1 flat screen
    float vr_distance = 3.0f;     // metres
    int vr_size = 100;            // percent
    int vr_depth = 100;           // 3D depth percent
    bool vr_seated = true;

    // Wheel + pad
    std::string wheel = "auto";   // auto, off, or a device GUID
    std::string wheel_name;       // shown when the chosen device is unplugged
    int wheel_range = 900;
    int wheel_ffb = 70;
    bool wheel_ffb_invert = false;
    int wheel_deadzone = 0;
    bool wheel_combined_pedals = false;
    int wheel_axis_steer = 0;      // axis numbers as the Live input shows them
    int wheel_axis_throttle = 1;
    int wheel_axis_brake = 2;
    int wheel_spring = 30;         // the game's "default spring" strength, percent
    bool wheel_trace = false;      // log every force command the game sends
    int pad_rumble = 100;

    // HF8 haptic pad
    bool hf8 = false;
    std::string hf8_port = "auto";
    int hf8_strength = 60;
    bool hf8_engine = true, hf8_road = true, hf8_impact = true, hf8_shift = true, hf8_brake = true;
    bool hf8_thighs = true, hf8_seat = true, hf8_back = true, hf8_shoulders = false;

    // Online
    bool online = false;
    std::string nickname;
    std::string server = "217.154.211.69";
    std::string room = "SPEC2";
    std::string net_id;  // 6 hex digits, made once per install

    // Updates + launcher
    int channel = 0;  // 0 stable, 1 test
    bool check_updates = true;
    int last_page = 0;

    bool load(const std::string &path);
    bool save(const std::string &path) const;
    void fill_defaults();  // net id, nickname
};

struct WindowSize {
    const char *label;
    int w, h;
};
inline constexpr WindowSize kWindowSizes[] = {
    {"Default (1280x720)", 0, 0}, {"1280 x 720", 1280, 720},   {"1600 x 900", 1600, 900},
    {"1920 x 1080", 1920, 1080},  {"2560 x 1440", 2560, 1440}, {"3840 x 2160", 3840, 2160},
};

struct Launch {
    std::vector<std::string> argv;
    platform::Env env;
    std::vector<std::string> problems;  // why it can't start yet (empty = ready)
};

// base_dir: folder holding ps2run, core.elf, memcards (the launcher's folder).
Launch build_launch(const Settings &s, const std::string &base_dir);

// "C:\...\x" for paths relative to base_dir, unchanged when absolute.
std::string resolve(const std::string &path, const std::string &base_dir);

}  // namespace gt4l
