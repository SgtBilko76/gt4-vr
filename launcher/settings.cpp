#include "settings.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <sstream>

namespace gt4l {

namespace {

std::string trim(std::string s) {
    const auto issp = [](unsigned char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    while (!s.empty() && issp(s.back())) s.pop_back();
    std::size_t i = 0;
    while (i < s.size() && issp(s[i])) ++i;
    return s.substr(i);
}

using Ini = std::map<std::string, std::string>;  // "section.key" -> value

Ini parse_ini(const std::string &text) {
    Ini ini;
    std::string section;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        line = trim(line);
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        if (line.front() == '[' && line.back() == ']') {
            section = trim(line.substr(1, line.size() - 2));
            continue;
        }
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        ini[section + "." + trim(line.substr(0, eq))] = trim(line.substr(eq + 1));
    }
    return ini;
}

struct Reader {
    const Ini &ini;
    void get(const char *key, std::string &v) const {
        if (auto it = ini.find(key); it != ini.end()) v = it->second;
    }
    void get(const char *key, int &v, int lo, int hi) const {
        if (auto it = ini.find(key); it != ini.end()) v = std::clamp(std::atoi(it->second.c_str()), lo, hi);
    }
    void get(const char *key, float &v, float lo, float hi) const {
        if (auto it = ini.find(key); it != ini.end()) v = std::clamp(static_cast<float>(std::atof(it->second.c_str())), lo, hi);
    }
    void get(const char *key, bool &v) const {
        if (auto it = ini.find(key); it != ini.end()) v = it->second == "1" || it->second == "true" || it->second == "yes";
    }
};

bool absolute(const std::string &p) {
    if (p.empty()) return false;
    if (p[0] == '/' || p[0] == '\\') return true;
    return p.size() > 1 && p[1] == ':';
}

bool valid_hex(const std::string &s, std::size_t n) {
    return s.size() == n && std::all_of(s.begin(), s.end(), [](char c) { return std::isxdigit(static_cast<unsigned char>(c)); });
}

std::string clean_room(const std::string &room) {
    std::string out;
    for (char c : room)
        if (std::isalnum(static_cast<unsigned char>(c)) && out.size() < 8) out += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return out.empty() ? "SPEC2" : out;
}

}  // namespace

void Settings::fill_defaults() {
    if (!valid_hex(net_id, 6)) net_id = platform::random_hex(6);
    if (nickname.empty()) nickname = "PC-" + net_id;
}

bool Settings::load(const std::string &path) {
    const std::string text = platform::read_text(path);
    if (text.empty()) {
        fill_defaults();
        return false;
    }
    const Ini ini = parse_ini(text);
    const Reader r{ini};
    r.get("game.iso", iso);
    r.get("game.elf", elf);
    r.get("game.memcard1", memcard1);
    r.get("game.memcard2", memcard2);
    r.get("display.window_mode", window_mode, 0, 1);
    r.get("display.window_size", window_size, 0, static_cast<int>(std::size(kWindowSizes)) - 1);
    r.get("display.widescreen", widescreen);
    r.get("display.scale", scale, 1, 3);
    r.get("display.deinterlace", deinterlace);
    r.get("display.hide_flares", hide_flares);
    r.get("display.smooth", smooth);
    r.get("display.aa", aa);
    r.get("display.res_target", res_target);
    r.get("display.fg_method", fg_method);
    r.get("display.fg_on", fg_on);
    r.get("display.fg_mult", fg_mult);
    r.get("display.fill", fill);
    r.get("textures.mode", textures, 0, 1);
    r.get("vr.enabled", vr);
    r.get("vr.view", vr_view, 0, 1);
    r.get("vr.distance", vr_distance, 1.0f, 8.0f);
    r.get("vr.size", vr_size, 50, 200);
    r.get("vr.depth", vr_depth, 0, 200);
    r.get("vr.seated", vr_seated);
    r.get("wheel.device", wheel);
    r.get("wheel.name", wheel_name);
    r.get("wheel.range", wheel_range, 180, 1080);
    r.get("wheel.ffb", wheel_ffb, 0, 100);
    r.get("wheel.ffb_invert", wheel_ffb_invert);
    r.get("wheel.deadzone", wheel_deadzone, 0, 20);
    r.get("wheel.combined_pedals", wheel_combined_pedals);
    r.get("wheel.axis_steer", wheel_axis_steer, 0, 15);
    r.get("wheel.axis_throttle", wheel_axis_throttle, 0, 15);
    r.get("wheel.axis_brake", wheel_axis_brake, 0, 15);
    r.get("wheel.spring", wheel_spring, 0, 100);
    r.get("wheel.trace", wheel_trace);
    r.get("pad.rumble", pad_rumble, 0, 100);
    r.get("hf8.enabled", hf8);
    r.get("hf8.port", hf8_port);
    r.get("hf8.strength", hf8_strength, 0, 100);
    r.get("hf8.engine", hf8_engine);
    r.get("hf8.road", hf8_road);
    r.get("hf8.impact", hf8_impact);
    r.get("hf8.shift", hf8_shift);
    r.get("hf8.brake", hf8_brake);
    r.get("hf8.thighs", hf8_thighs);
    r.get("hf8.seat", hf8_seat);
    r.get("hf8.back", hf8_back);
    r.get("hf8.shoulders", hf8_shoulders);
    r.get("online.enabled", online);
    r.get("online.nickname", nickname);
    r.get("online.server", server);
    r.get("online.room", room);
    r.get("online.net_id", net_id);
    r.get("updates.channel", channel, 0, 1);
    r.get("updates.check", check_updates);
    r.get("launcher.page", last_page, 0, 16);
    room = clean_room(room);
    fill_defaults();
    return true;
}

bool Settings::save(const std::string &path) const {
    std::ostringstream o;
    const auto b = [](bool v) { return v ? "1" : "0"; };
    o << "; Gran Turismo 4 Spec II (PC) - written by GT4Launcher. Edit with the launcher.\n";
    o << "[game]\niso = " << iso << "\nelf = " << elf << "\nmemcard1 = " << memcard1 << "\nmemcard2 = " << memcard2 << "\n\n";
    o << "[display]\nwindow_mode = " << window_mode << "\nwindow_size = " << window_size << "\nwidescreen = " << b(widescreen)
      << "\nscale = " << scale << "\ndeinterlace = " << b(deinterlace) << "\nhide_flares = " << b(hide_flares)
      << "\nsmooth = " << b(smooth) << "\naa = " << aa << "\nres_target = " << res_target
      << "\nfg_method = " << fg_method << "\nfg_on = " << fg_on << "\nfg_mult = " << fg_mult
      << "\nfill = " << fill << "\n\n";
    o << "[textures]\nmode = " << textures << "\n\n";
    o << "[vr]\nenabled = " << b(vr) << "\nview = " << vr_view << "\ndistance = " << vr_distance << "\nsize = " << vr_size
      << "\ndepth = " << vr_depth << "\nseated = " << b(vr_seated) << "\n\n";
    o << "[wheel]\ndevice = " << wheel << "\nname = " << wheel_name << "\nrange = " << wheel_range << "\nffb = " << wheel_ffb
      << "\nffb_invert = " << b(wheel_ffb_invert) << "\ndeadzone = " << wheel_deadzone
      << "\ncombined_pedals = " << b(wheel_combined_pedals)
      << "\naxis_steer = " << wheel_axis_steer << "\naxis_throttle = " << wheel_axis_throttle
      << "\naxis_brake = " << wheel_axis_brake << "\nspring = " << wheel_spring << "\ntrace = " << b(wheel_trace) << "\n\n";
    o << "[pad]\nrumble = " << pad_rumble << "\n\n";
    o << "[hf8]\nenabled = " << b(hf8) << "\nport = " << hf8_port << "\nstrength = " << hf8_strength << "\nengine = " << b(hf8_engine)
      << "\nroad = " << b(hf8_road) << "\nimpact = " << b(hf8_impact) << "\nshift = " << b(hf8_shift) << "\nbrake = " << b(hf8_brake)
      << "\nthighs = " << b(hf8_thighs) << "\nseat = " << b(hf8_seat) << "\nback = " << b(hf8_back)
      << "\nshoulders = " << b(hf8_shoulders) << "\n\n";
    o << "[online]\nenabled = " << b(online) << "\nnickname = " << nickname << "\nserver = " << server << "\nroom = " << room
      << "\nnet_id = " << net_id << "\n\n";
    o << "[updates]\nchannel = " << channel << "\ncheck = " << b(check_updates) << "\n\n";
    o << "[launcher]\npage = " << last_page << "\n";
    return platform::write_text(path, o.str());
}

std::string resolve(const std::string &path, const std::string &base_dir) {
    if (path.empty() || absolute(path)) return path;
    return platform::join(base_dir, path);
}

Launch build_launch(const Settings &s, const std::string &base_dir) {
    Launch L;
    const std::string game = platform::join(base_dir, std::string("ps2run") + platform::kExe);
    const std::string elf = resolve(s.elf, base_dir);
    const std::string iso = resolve(s.iso, base_dir);
    if (!platform::exists(game)) L.problems.push_back("ps2run" + std::string(platform::kExe) + " is missing next to the launcher.");
    // core.elf missing is fine: the launcher makes it from the disc image (game_setup.cpp) on Play.
    if (s.iso.empty()) L.problems.push_back("Choose your Gran Turismo 4 Spec II 1.10 disc image (.iso): Play page, \"Your game\".");
    else if (!platform::exists(iso)) L.problems.push_back("The disc image was not found: " + iso);

    const std::string mc1 = resolve(s.memcard1, base_dir), mc2 = resolve(s.memcard2, base_dir);
    platform::make_dirs(platform::parent_dir(mc1));
    platform::make_dirs(platform::parent_dir(mc2));

    L.argv = {game, elf, "--disc", iso, "--memcard", mc1, "--memcard2", mc2};
    L.argv.push_back(s.window_mode == 1 ? "--fullscreen" : "--window");
    if (s.widescreen) L.argv.push_back("--widescreen");

    auto &e = L.env;
    // Every variable the launcher manages is listed, so turning something off removes it again.
    const WindowSize &ws = kWindowSizes[std::clamp(s.window_size, 0, static_cast<int>(std::size(kWindowSizes)) - 1)];
    e["PS2_WINDOW_TITLE"] = "Gran Turismo 4 Spec II";
    e["PS2_WINDOW_SIZE"] = ws.w ? std::to_string(ws.w) + "x" + std::to_string(ws.h) : "";
    e["PS2_WINDOW_FILTER"] = s.smooth ? "" : "nearest";
    e["PS2_SCALE"] = s.scale > 1 ? std::to_string(s.scale) : "";
    e["PS2_NO_DEINTERLACE"] = s.deinterlace ? "" : "1";
    e["PS2_GS_HIDE_FLARES"] = s.hide_flares ? "" : "0";

    e["GT4PC_VR"] = s.vr ? "1" : "";
    e["GT4PC_VR_VIEW"] = s.vr ? (s.vr_view == 0 ? "curved" : "flat") : "";
    e["GT4PC_VR_DISTANCE"] = s.vr ? std::to_string(s.vr_distance) : "";
    e["GT4PC_VR_SIZE"] = s.vr ? std::to_string(s.vr_size) : "";
    e["GT4PC_VR_DEPTH"] = s.vr ? std::to_string(s.vr_depth) : "";
    e["GT4PC_VR_SEATED"] = s.vr ? (s.vr_seated ? "1" : "0") : "";

    e["GT4PC_WHEEL"] = s.wheel.empty() ? "auto" : s.wheel;
    e["GT4PC_WHEEL_RANGE"] = std::to_string(s.wheel_range);
    e["GT4PC_WHEEL_FFB"] = std::to_string(s.wheel_ffb);
    e["GT4PC_WHEEL_FFB_INVERT"] = s.wheel_ffb_invert ? "1" : "";
    e["GT4PC_WHEEL_DEADZONE"] = s.wheel_deadzone ? std::to_string(s.wheel_deadzone) : "";
    e["GT4PC_WHEEL_PEDALS"] = s.wheel_combined_pedals ? "combined" : "";
    e["GT4PC_WHEEL_AXES"] = "steer=" + std::to_string(s.wheel_axis_steer) + ",throttle=" + std::to_string(s.wheel_axis_throttle)
                             + ",brake=" + std::to_string(s.wheel_axis_brake);
    e["GT4PC_WHEEL_SPRING"] = std::to_string(s.wheel_spring);
    e["GT4PC_WHEEL_TRACE"] = s.wheel_trace ? "1" : "";
    e["GT4PC_PAD_RUMBLE"] = std::to_string(s.pad_rumble);

    // Upscaling (like GT5 recomp launcher: LD_AA, LD_RES_TARGET, etc.)
    e["LD_AA"] = s.aa;
    e["LD_RES_TARGET"] = s.res_target;
    e["LD_FG_METHOD"] = s.fg_method;
    e["LD_FRAMEGEN"] = s.fg_on;
    e["LD_FRAMEGEN_MULT"] = s.fg_mult;
    e["LD_FILL"] = s.fill;
    e["GT4PC_TEXTURES"] = std::to_string(s.textures);

    std::string effects, zones;
    const auto add = [](std::string &list, bool on, const char *name) {
        if (on) list += (list.empty() ? "" : ",") + std::string(name);
    };
    add(effects, s.hf8_engine, "engine");
    add(effects, s.hf8_road, "road");
    add(effects, s.hf8_impact, "impact");
    add(effects, s.hf8_shift, "shift");
    add(effects, s.hf8_brake, "brake");
    add(zones, s.hf8_thighs, "thighs");
    add(zones, s.hf8_seat, "seat");
    add(zones, s.hf8_back, "back");
    add(zones, s.hf8_shoulders, "shoulders");
    e["GT4PC_HF8"] = s.hf8 ? (s.hf8_port.empty() ? "auto" : s.hf8_port) : "";
    e["GT4PC_HF8_STRENGTH"] = s.hf8 ? std::to_string(s.hf8_strength) : "";
    e["GT4PC_HF8_EFFECTS"] = s.hf8 ? effects : "";
    e["GT4PC_HF8_ZONES"] = s.hf8 ? zones : "";

    // Online: Spec II's Multi-LAN entry (runtime RAM patch) + the relay. Own product code keeps
    // Spec II players apart from retail GT4 players on the same relay.
    const std::string mac = "00:04:1f:" + s.net_id.substr(0, 2) + ":" + s.net_id.substr(2, 2) + ":" + s.net_id.substr(4, 2);
    e["PS2_GT4_SPEC2LAN"] = s.online ? "1" : "";
    e["PS2_GT4_NETFIX"] = s.online ? "1" : "";  // Spec II 1.10 script bug: Multi-LAN hangs without it
    e["PS2_NET_SERVER"] = s.online ? s.server : "";
    e["PS2_NET_PRODUCT"] = s.online ? "SPEC2V110" : "";
    e["PS2_NET_GROUP"] = s.online ? s.room : "";
    e["PS2_NET_NAME"] = s.online ? s.nickname : "";
    e["PS2_NET_MAC"] = s.online && s.net_id.size() == 6 ? mac : "";
    e["PS2_PLAYER_NAME"] = s.online ? s.nickname : "";
    e["PS2_RESULTS_SERVER"] = "off";
    return L;
}

}  // namespace gt4l
