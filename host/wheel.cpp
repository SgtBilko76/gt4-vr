#include "wheel.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <set>
#include <functional>
#include <string>

#include "ps2/system.hpp"

namespace desktop_wheel {

// Mapping globals and pure helpers. detail:: aliases the pure functions for the test build.
namespace {

// ---- settings (launcher: Controls page) -------------------------------------------------------
// The mapping is a pure function of the environment: every check below can be tested by setting
// GT4PC_WHEEL* variables and calling the same code (launcher/tests/wheel_test.cpp links it in).
struct Config {
    std::string device = "auto";  // auto | off | SDL GUID
    int range = 900;               // rotation the wheel is set to in its own software
    int ffb = 70;                  // percent
    bool invert = false;
    int deadzone = 0;              // percent of half the travel
    bool combined = false;         // throttle + brake on one axis
    int spring = 30;               // the game's "default spring" strength, percent
    int axis_steer = 0, axis_throttle = 1, axis_brake = 2;
    bool trace = false;
};

int env_int(const char *name, int fallback, int lo, int hi) {
    const char *v = std::getenv(name);
    return v && *v ? std::clamp(std::atoi(v), lo, hi) : fallback;
}

Config load_config() {
    Config c;
    if (const char *v = std::getenv("GT4PC_WHEEL"); v && *v) c.device = v;
    c.range = env_int("GT4PC_WHEEL_RANGE", 900, 180, 1080);
    c.ffb = env_int("GT4PC_WHEEL_FFB", 70, 0, 100);
    c.invert = env_int("GT4PC_WHEEL_FFB_INVERT", 0, 0, 1) == 1;
    c.deadzone = env_int("GT4PC_WHEEL_DEADZONE", 0, 0, 20);
    c.spring = env_int("GT4PC_WHEEL_SPRING", 30, 0, 100);
    if (const char *v = std::getenv("GT4PC_WHEEL_PEDALS"); v && std::strstr(v, "combined")) c.combined = true;
    // GT4PC_WHEEL_AXES=steer=0,throttle=1,brake=2 (axis numbers as the launcher's Live input shows them, from 0)
    if (const char *v = std::getenv("GT4PC_WHEEL_AXES")) {
        std::string s = v;
        auto get = [&](const char *key, int &out) {
            const auto at = s.find(key);
            if (at != std::string::npos) out = std::clamp(std::atoi(s.c_str() + at + std::strlen(key)), 0, 15);
        };
        get("steer=", c.axis_steer);
        get("throttle=", c.axis_throttle);
        get("brake=", c.axis_brake);
    }
    c.trace = std::getenv("GT4PC_WHEEL_TRACE") != nullptr;
    return c;
}

// Re-read each time: the launcher may start ps2run with different settings, and a test can
// change the environment between cases.
const Config &config() {
    static Config c = load_config();
    c = load_config();
    return c;
}

// ---- device ------------------------------------------------------------------------------------
SDL_Joystick *g_joy = nullptr;
SDL_Haptic *g_haptic = nullptr;
SDL_JoystickID g_id = -1;
unsigned g_haptic_caps = 0;
std::array<Sint16, 16> g_rest{};  // pedal axes at rest, sampled when the wheel opens
float g_force = 0.0f;

bool looks_like_wheel(int index) {
    if (SDL_JoystickGetDeviceType(index) == SDL_JOYSTICK_TYPE_WHEEL) return true;
    const unsigned vid = SDL_JoystickGetDeviceVendor(index), pid = SDL_JoystickGetDeviceProduct(index);
    if (vid == 0x046d && (pid & 0xFF00) == 0xC200) return true;   // Logitech wheels (G25..G923, DFP, MOMO)
    if (vid == 0x044f && (pid & 0xFF00) == 0xB600) return true;   // Thrustmaster T-series
    if (vid == 0x0eb7) return true;                               // Fanatec
    const char *name = SDL_JoystickNameForIndex(index);
    if (!name) return false;
    std::string n = name;
    for (char &ch : n) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return n.find("wheel") != std::string::npos || n.find("racing") != std::string::npos;
}

bool chosen(int index) {
    const Config &c = config();
    if (c.device == "off") return false;
    if (c.device == "auto") return looks_like_wheel(index);
    char guid[64];
    SDL_JoystickGetGUIDString(SDL_JoystickGetDeviceGUID(index), guid, sizeof guid);
    return c.device == guid;
}

// ---- force feedback: the DFP's Logitech classic commands -> SDL haptic effects -----------------
enum Kind { Constant, Spring, Damper, Friction, KindCount };
struct Slot {
    int id[KindCount] = {-1, -1, -1, -1};
    int loaded = -1;
};
std::array<Slot, 4> g_slots;
int g_default_spring = -1;
std::set<int> g_warned;

// lg_ff.h ff_lg_u8_to_s16: 127 / 128 = centre
int u8_to_s16(int c) {
    if (c < 128) c++;
    return (c - 128) * 32767 / 127;
}

int coef(bool hi_res, int k, int s) {
    static const int coefs[8][2] = {{1, 16}, {1, 8}, {3, 16}, {1, 4}, {3, 8}, {2, 4}, {3, 4}, {4, 4}};
    const int num = hi_res ? (k & 0xF) : coefs[k & 7][0];
    const int den = hi_res ? 15 : coefs[k & 7][1];
    const int v = 32767 * num / den;
    return (s & 1) ? -v : v;
}

Sint16 scaled(int v) {
    return static_cast<Sint16>(std::clamp(v * config().ffb / 100, -32767, 32767));
}

void steering_direction(SDL_HapticDirection &d) {
    d.type = SDL_HAPTIC_STEERING_AXIS;
    d.dir[0] = 0;
}

SDL_HapticEffect constant(int force) {
    SDL_HapticEffect e{};
    e.type = SDL_HAPTIC_CONSTANT;
    steering_direction(e.constant.direction);
    e.constant.length = SDL_HAPTIC_INFINITY;
    e.constant.level = scaled(config().invert ? -force : force);
    return e;
}

SDL_HapticEffect condition(Uint16 type, int left_coef, int right_coef, int left_sat, int right_sat, int deadband, int center) {
    SDL_HapticEffect e{};
    e.type = type;
    steering_direction(e.condition.direction);
    e.condition.length = SDL_HAPTIC_INFINITY;
    e.condition.left_coeff[0] = scaled(left_coef);
    e.condition.right_coeff[0] = scaled(right_coef);
    e.condition.left_sat[0] = static_cast<Uint16>(std::clamp(left_sat, 0, 0xFFFF));
    e.condition.right_sat[0] = static_cast<Uint16>(std::clamp(right_sat, 0, 0xFFFF));
    e.condition.deadband[0] = static_cast<Uint16>(std::clamp(deadband, 0, 0xFFFF));
    e.condition.center[0] = static_cast<Sint16>(std::clamp(center, -32767, 32767));
    return e;
}

unsigned sdl_type(int kind) {
    switch (kind) {
    case Constant: return SDL_HAPTIC_CONSTANT;
    case Spring: return SDL_HAPTIC_SPRING;
    case Damper: return SDL_HAPTIC_DAMPER;
    default: return SDL_HAPTIC_FRICTION;
    }
}

// Effect for DFP slot i from a download command, or false (unsupported / not this slot).
bool convert(const std::uint8_t *c, int i, int &kind, SDL_HapticEffect &out) {
    const int type = c[1];
    int p[5];
    for (int k = 0; k < 5; ++k) p[k] = c[2 + k];
    switch (type) {
    case 0x00:  // constant: one level per slot
        if (i > 3) return false;
        kind = Constant;
        out = constant(-u8_to_s16(p[i]));  // Logitech 0 = full force one way
        g_force = std::max(g_force, static_cast<float>(std::abs(u8_to_s16(p[i]))) / 32767.0f);
    return true;
    case 0x08:  // variable: its initial level as a constant force
        if (i != 0 && i != 2) return false;
        kind = Constant;
        out = constant(-u8_to_s16(i == 0 ? p[0] : p[1]));
        return true;
    case 0x01:    // spring
    case 0x0B: {  // high resolution spring
        const bool hi = type == 0x0B;
        const int k1 = p[2] & 0xF, k2 = p[2] >> 4, s1 = p[3] & 0xF, s2 = p[3] >> 4;
        int center, deadband;
        if (hi) {
            const int d1 = ((p[0] << 3) | ((s1 >> 1) & 7)) * 0xFFFF / 0x7FF;
            const int d2 = ((p[1] << 3) | ((s2 >> 1) & 7)) * 0xFFFF / 0x7FF;
            const int mid = (d1 + d2) / 2 - 32768;
            center = mid < 0 ? mid + 1 : mid;
            deadband = std::max(0, d2 - d1);
        } else {
            center = u8_to_s16((p[0] + p[1]) / 2);
            deadband = std::max(0, p[1] - p[0]) * 0xFFFF / 255;
        }
        const int sat = p[4] * 0xFFFF / 255;
        kind = Spring;
        out = condition(SDL_HAPTIC_SPRING, coef(hi, k1, s1), coef(hi, k2, s2), sat, sat, deadband, center);
        return true;
    }
    case 0x02:    // damper
    case 0x0C: {  // high resolution damper
        const bool hi = type == 0x0C;
        const int sat = hi ? p[4] * 0xFFFF / 255 : 0xFFFF;
        kind = Damper;
        out = condition(SDL_HAPTIC_DAMPER, coef(hi, p[0], p[1]), coef(hi, p[2], p[3]), sat, sat, 0, 0);
        return true;
    }
    case 0x03: {  // auto centre spring
        const int sat = p[2] * 0xFFFF / 255;
        kind = Spring;
        out = condition(SDL_HAPTIC_SPRING, coef(false, p[0], 0), coef(false, p[1], 0), sat, sat, 0, 0);
        return true;
    }
    case 0x0E: {  // friction
        const int sat = p[2] * 0xFFFF / 255;
        const int l = p[0] * 32767 / 255 * ((p[3] & 1) ? -1 : 1);
        const int r = p[1] * 32767 / 255 * (((p[3] >> 4) & 1) ? -1 : 1);
        kind = Friction;
        out = condition(SDL_HAPTIC_FRICTION, l, r, sat, sat, 0, 0);
        return true;
    }
    default:
        if (g_warned.insert(type).second) std::fprintf(stderr, "[wheel] force effect type 0x%02x not supported\n", type);
        return false;
    }
}

void set_running(int id, bool run) {
    if (!g_haptic || id < 0) return;
    if (run) SDL_HapticRunEffect(g_haptic, id, SDL_HAPTIC_INFINITY);
    else SDL_HapticStopEffect(g_haptic, id);
}

// Uploads into the slot's effect of this kind (made on first use).
int upload(Slot &slot, int kind, SDL_HapticEffect &e) {
    if (!(g_haptic_caps & sdl_type(kind))) return -1;
    int &id = slot.id[kind];
    if (id < 0) id = SDL_HapticNewEffect(g_haptic, &e);
    else if (SDL_HapticUpdateEffect(g_haptic, id, &e) < 0) {
        SDL_HapticDestroyEffect(g_haptic, id);
        id = SDL_HapticNewEffect(g_haptic, &e);
    }
    return id;
}

void force_command(const std::uint8_t *c) {
    if (config().trace)
        std::fprintf(stderr, "[wheel] ff %02X %02X %02X %02X %02X %02X %02X\n", c[0], c[1], c[2], c[3], c[4], c[5], c[6]);
    if (!g_haptic || config().ffb == 0) return;
    const int b0 = c[0];
    if (b0 == 0xF8) {  // extended: steering range etc. Range is set in the wheel's own software on PC.
        if (g_warned.insert(0x100 | c[1]).second)
            std::fprintf(stderr, "[wheel] game asks for extended command 0x%02x (range: set it in the wheel's software)\n", c[1]);
        return;
    }
    const int cmd = b0 & 0x0F, slots = b0 >> 4;
    switch (cmd) {
    case 0x00:    // download
    case 0x01: {  // download and play
        for (int i = 0; i < 4; ++i) {
            if (!(slots & (1 << i))) continue;
            int kind = 0;
            SDL_HapticEffect e{};
            if (!convert(c, i, kind, e)) continue;
            Slot &s = g_slots[i];
            if (s.loaded >= 0 && s.loaded != kind) set_running(s.id[s.loaded], false);
            const int id = upload(s, kind, e);
            if (id < 0) continue;
            if (cmd == 0x01) set_running(id, true);
            s.loaded = kind;
        }
        break;
    }
    case 0x02:  // play
    case 0x03:  // stop
        for (int i = 0; i < 4; ++i)
            if ((slots & (1 << i)) && g_slots[i].loaded >= 0) set_running(g_slots[i].id[g_slots[i].loaded], cmd == 0x02);
        break;
    case 0x04:  // default spring on
    case 0x05:  // default spring off
        if (g_default_spring < 0 && (g_haptic_caps & SDL_HAPTIC_SPRING) && config().spring > 0) {
            const int k = 32767 * config().spring / 100;
            SDL_HapticEffect e = condition(SDL_HAPTIC_SPRING, k, k, 0xFFFF, 0xFFFF, 0, 0);
            g_default_spring = SDL_HapticNewEffect(g_haptic, &e);
        }
        set_running(g_default_spring, cmd == 0x04);
        break;
    default:
        if (g_warned.insert(0x200 | cmd).second) std::fprintf(stderr, "[wheel] force command 0x%02x ignored\n", b0);
        break;
    }
}

// ---- input -------------------------------------------------------------------------------------
// G920 / G29 button order (DirectInput and SDL): A, B, X, Y, right paddle, left paddle, Menu, View,
// RSB, LSB -> DFP Cross, Triangle, Circle, Square, R1, L1, Start, Select, R3, L3 (as on the Quest).
std::uint16_t dfp_buttons(SDL_Joystick *j) {
    static const int kMap[11] = {0, 3, 2, 1, 4, 5, 9, 8, 10, 11, -1};
    std::uint16_t out = 0;
    const int n = std::min(SDL_JoystickNumButtons(j), 11);
    for (int i = 0; i < n; ++i)
        if (SDL_JoystickGetButton(j, i) && kMap[i] >= 0) out |= static_cast<std::uint16_t>(1u << kMap[i]);
    return out;
}

std::uint8_t dfp_hat(SDL_Joystick *j) {
    if (SDL_JoystickNumHats(j) < 1) return 8;
    switch (SDL_JoystickGetHat(j, 0)) {
    case SDL_HAT_UP: return 0;
    case SDL_HAT_RIGHTUP: return 1;
    case SDL_HAT_RIGHT: return 2;
    case SDL_HAT_RIGHTDOWN: return 3;
    case SDL_HAT_DOWN: return 4;
    case SDL_HAT_LEFTDOWN: return 5;
    case SDL_HAT_LEFT: return 6;
    case SDL_HAT_LEFTUP: return 7;
    default: return 8;
    }
}

// 0 = released, 1 = fully pressed. The released end is the one the pedal rested at when the wheel
// was opened; an axis that read mid-way then (no event yet) is taken as Logitech: released = +max.
using AxisReader = std::function<int()>;
float pedal(int axis, const AxisReader &read_axis = {}) {
    AxisReader read = read_axis;
    if (!read) {
        if (!g_joy || axis >= SDL_JoystickNumAxes(g_joy)) return 0.0f;
        read = [j = g_joy, axis] { return SDL_JoystickGetAxis(j, axis); };
    }
    const int v = read();
    const int rest = g_rest[static_cast<std::size_t>(axis)];
    const bool released_low = rest < -16000;
    const float t = released_low ? (v + 32768) / 65535.0f : (32767 - v) / 65535.0f;
    return std::clamp((t - 0.02f) / 0.96f, 0.0f, 1.0f);  // a little dead travel at both ends
}

}  // namespace

namespace detail {
using ::desktop_wheel::u8_to_s16;
using ::desktop_wheel::coef;
using ::desktop_wheel::scaled;
using ::desktop_wheel::pedal;
using ::desktop_wheel::looks_like_wheel;
using ::desktop_wheel::chosen;
}  // namespace detail

bool claims(int device_index) {
    if (g_joy && SDL_JoystickGetDeviceInstanceID(device_index) == g_id) return true;
    return !g_joy && chosen(device_index);
}

void open() {
    if (g_joy || config().device == "off") return;
    for (int i = 0; i < SDL_NumJoysticks(); ++i) {
        if (!chosen(i)) continue;
        g_joy = SDL_JoystickOpen(i);
        if (!g_joy) continue;
        g_id = SDL_JoystickInstanceID(g_joy);
        SDL_JoystickUpdate();
        for (int a = 0; a < std::min(SDL_JoystickNumAxes(g_joy), 16); ++a) g_rest[static_cast<std::size_t>(a)] = SDL_JoystickGetAxis(g_joy, a);
        g_haptic = SDL_HapticOpenFromJoystick(g_joy);
        g_haptic_caps = g_haptic ? SDL_HapticQuery(g_haptic) : 0;
        if (g_haptic) {
            if (g_haptic_caps & SDL_HAPTIC_AUTOCENTER) SDL_HapticSetAutocenter(g_haptic, 0);  // the game sends its own spring
            if (g_haptic_caps & SDL_HAPTIC_GAIN) SDL_HapticSetGain(g_haptic, 100);
        }
        const Config &c = config();
        std::fprintf(stderr, "[wheel] %s [%04x:%04x]: %d axes, %d buttons; force feedback %s%s%s%s%s (%d %%)\n",
                     SDL_JoystickName(g_joy), SDL_JoystickGetVendor(g_joy), SDL_JoystickGetProduct(g_joy),
                     SDL_JoystickNumAxes(g_joy), SDL_JoystickNumButtons(g_joy), g_haptic ? "" : "NONE",
                     g_haptic_caps & SDL_HAPTIC_CONSTANT ? "constant " : "", g_haptic_caps & SDL_HAPTIC_SPRING ? "spring " : "",
                     g_haptic_caps & SDL_HAPTIC_DAMPER ? "damper " : "", g_haptic_caps & SDL_HAPTIC_FRICTION ? "friction" : "", c.ffb);
        std::fprintf(stderr, "[wheel] axes: steer %d, throttle %d, brake %d%s; rotation %d deg; rest values:", c.axis_steer,
                     c.axis_throttle, c.combined ? c.axis_throttle : c.axis_brake, c.combined ? " (combined)" : "", c.range);
        for (int a = 0; a < std::min(SDL_JoystickNumAxes(g_joy), 8); ++a) std::fprintf(stderr, " %d", g_rest[static_cast<std::size_t>(a)]);
        std::fprintf(stderr, "\n");
        return;
    }
}

void on_removed(SDL_JoystickID id) {
    if (!g_joy || id != g_id) return;
    std::fprintf(stderr, "[wheel] unplugged\n");
    close();
}

void close() {
    if (g_haptic) {
        SDL_HapticStopAll(g_haptic);
        SDL_HapticClose(g_haptic);
    }
    if (g_joy) SDL_JoystickClose(g_joy);
    g_haptic = nullptr;
    g_joy = nullptr;
    g_id = -1;
    g_slots = {};
    g_default_spring = -1;
    ps2::set_usb_wheel(ps2::UsbWheel{});
}

void poll() {
    std::uint8_t cmd[7];
    if (!g_joy) {
        while (ps2::take_usb_wheel_ff(cmd)) {}  // drop: nothing to play them on
        return;
    }
    const Config &c = config();
    ps2::UsbWheel u;
    u.connected = true;
    // Steering: the DFP turns 900 deg over 0..16383. A wheel set to `range` deg maps 1:1.
    float steer = SDL_JoystickGetAxis(g_joy, c.axis_steer) / 32767.0f;
    const float dz = c.deadzone / 100.0f;
    if (dz > 0.0f) steer = std::fabs(steer) <= dz ? 0.0f : std::copysign((std::fabs(steer) - dz) / (1.0f - dz), steer);
    steer *= static_cast<float>(c.range) / 900.0f;
    u.steering = static_cast<std::uint16_t>(std::clamp((steer + 1.0f) * 8191.5f, 0.0f, 16383.0f));
    float throttle, brake;
    if (c.combined) {
        const float v = SDL_JoystickGetAxis(g_joy, c.axis_throttle) / 32767.0f;  // one way throttle, the other brake
        throttle = std::clamp(-v, 0.0f, 1.0f);
        brake = std::clamp(v, 0.0f, 1.0f);
    } else {
        throttle = pedal(c.axis_throttle);
        brake = pedal(c.axis_brake);
    }
    u.throttle = static_cast<std::uint8_t>(255 - std::lround(throttle * 255.0f));
    u.brake = static_cast<std::uint8_t>(255 - std::lround(brake * 255.0f));
    u.buttons = dfp_buttons(g_joy);
    u.hat = dfp_hat(g_joy);
    ps2::set_usb_wheel(u);

    g_force *= 0.85f;  // decays between commands
    while (ps2::take_usb_wheel_ff(cmd)) force_command(cmd);
}

float force_activity() { return g_force; }

}  // namespace desktop_wheel
