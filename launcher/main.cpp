// GT4Launcher: settings window + updater for the Gran Turismo 4 Spec II PC build (Windows + Linux).
// Layout and look follow the GT5 recomp launcher: banner, pages on the left, one setting per row with
// a short explanation under it, status line and a big PLAY button at the bottom.
#include <SDL.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "../host/hf8.hpp"
#include "backends/imgui_impl_sdl2.h"
#include "backends/imgui_impl_sdlrenderer2.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "misc/cpp/imgui_stdlib.h"
#include "game_setup.hpp"
#include "platform.hpp"
#include "settings.hpp"
#include "updater.hpp"

#ifndef GT4L_VERSION
#define GT4L_VERSION "0.0.0-dev"
#endif
#ifndef GT4L_REPO
#define GT4L_REPO "SgtBilko76/gt4-vr"
#endif
#ifndef GT4L_TAG_PREFIX
#define GT4L_TAG_PREFIX "pc-specii-v"
#endif
#ifndef GT4L_GPU_RENDERER
#define GT4L_GPU_RENDERER 0
#endif

extern const unsigned char gt4l_font_regular[];
extern const unsigned int gt4l_font_regular_size;
extern const unsigned char gt4l_font_bold[];
extern const unsigned int gt4l_font_bold_size;
extern const unsigned char gt4l_banner[];
extern const unsigned int gt4l_banner_size;

namespace pf = gt4l::platform;
using gt4l::Settings;
using gt4l::Updater;

namespace {

// ---- look -----------------------------------------------------------------------------------
constexpr ImU32 rgb(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }
const ImVec4 kText = ImVec4(0.92f, 0.93f, 0.95f, 1.0f);
const ImVec4 kDim = ImVec4(0.55f, 0.58f, 0.63f, 1.0f);
const ImVec4 kGood = ImVec4(0.45f, 0.80f, 0.50f, 1.0f);
const ImVec4 kWarn = ImVec4(0.98f, 0.72f, 0.30f, 1.0f);
const ImVec4 kBad = ImVec4(0.95f, 0.40f, 0.40f, 1.0f);
constexpr ImU32 kBg = rgb(21, 23, 29);
constexpr ImU32 kNavBg = rgb(25, 28, 35);
constexpr ImU32 kNavSel = rgb(38, 42, 51);
constexpr ImU32 kNavHover = rgb(31, 34, 42);
constexpr ImU32 kRed = rgb(210, 32, 40);
constexpr ImU32 kRedHover = rgb(232, 45, 52);
constexpr ImU32 kBlue = rgb(38, 72, 140);

constexpr float kHeaderH = 140.0f;
constexpr float kNavW = 180.0f;
constexpr float kBottomH = 86.0f;
constexpr float kWidgetX = 250.0f;
constexpr float kWidgetW = 300.0f;

ImFont *g_font = nullptr, *g_small = nullptr, *g_bold = nullptr, *g_heading = nullptr, *g_title = nullptr, *g_play = nullptr;
SDL_Texture *g_banner_tex = nullptr;  // GT4 cover art, loaded from the embedded BMP (see main())

void apply_style() {
    ImGuiStyle &s = ImGui::GetStyle();
    s.WindowRounding = 0;
    s.ChildRounding = 0;
    s.FrameRounding = 0;
    s.PopupRounding = 0;
    s.ScrollbarRounding = 0;
    s.GrabRounding = 0;
    s.FrameBorderSize = 1.0f;
    s.WindowBorderSize = 0;
    s.ChildBorderSize = 1.0f;
    s.FramePadding = ImVec2(10, 6);
    s.ItemSpacing = ImVec2(10, 6);
    s.ScrollbarSize = 12;
    s.GrabMinSize = 14;
    ImVec4 *c = s.Colors;
    c[ImGuiCol_Text] = kText;
    c[ImGuiCol_TextDisabled] = kDim;
    c[ImGuiCol_WindowBg] = ImGui::ColorConvertU32ToFloat4(kBg);
    c[ImGuiCol_ChildBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_PopupBg] = ImVec4(0.06f, 0.07f, 0.08f, 1.0f);
    c[ImGuiCol_Border] = ImVec4(0.33f, 0.35f, 0.40f, 1.0f);
    c[ImGuiCol_FrameBg] = ImVec4(0.055f, 0.063f, 0.078f, 1.0f);
    c[ImGuiCol_FrameBgHovered] = ImVec4(0.10f, 0.11f, 0.14f, 1.0f);
    c[ImGuiCol_FrameBgActive] = ImVec4(0.12f, 0.13f, 0.17f, 1.0f);
    c[ImGuiCol_Button] = ImVec4(0.16f, 0.17f, 0.21f, 1.0f);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.22f, 0.24f, 0.29f, 1.0f);
    c[ImGuiCol_ButtonActive] = ImVec4(0.27f, 0.29f, 0.35f, 1.0f);
    c[ImGuiCol_Header] = ImVec4(0.20f, 0.22f, 0.27f, 1.0f);
    c[ImGuiCol_HeaderHovered] = ImVec4(0.24f, 0.26f, 0.32f, 1.0f);
    c[ImGuiCol_HeaderActive] = ImVec4(0.28f, 0.30f, 0.37f, 1.0f);
    c[ImGuiCol_CheckMark] = ImGui::ColorConvertU32ToFloat4(kRed);
    c[ImGuiCol_SliderGrab] = ImGui::ColorConvertU32ToFloat4(kRed);
    c[ImGuiCol_SliderGrabActive] = ImGui::ColorConvertU32ToFloat4(kRedHover);
    c[ImGuiCol_PlotHistogram] = ImGui::ColorConvertU32ToFloat4(kRed);
    c[ImGuiCol_ScrollbarBg] = ImVec4(0.09f, 0.10f, 0.12f, 1.0f);
    c[ImGuiCol_ScrollbarGrab] = ImVec4(0.30f, 0.32f, 0.37f, 1.0f);
    c[ImGuiCol_Separator] = ImVec4(0.25f, 0.27f, 0.31f, 1.0f);
}

void load_fonts() {
    ImGuiIO &io = ImGui::GetIO();
    io.Fonts->Clear();
    std::string regular, bold;
#ifdef _WIN32
    // Segoe UI as in the GT5 launcher, when Windows has it; the built-in DejaVu Sans otherwise.
    char windir[260] = "C:\\Windows";
    if (const char *w = std::getenv("WINDIR")) std::snprintf(windir, sizeof windir, "%s", w);
    const std::string r = std::string(windir) + "\\Fonts\\segoeui.ttf", b = std::string(windir) + "\\Fonts\\segoeuib.ttf";
    if (pf::exists(r) && pf::exists(b)) regular = r, bold = b;
#endif
    static const ImWchar ranges[] = {0x0020, 0x00FF, 0x2013, 0x2026, 0x2190, 0x2193, 0x2713, 0x2717, 0};
    auto add = [&](const std::string &path, const unsigned char *data, unsigned size, float px) {
        ImFontConfig cfg;
        cfg.OversampleH = 2;
        cfg.FontDataOwnedByAtlas = false;
        if (!path.empty()) return io.Fonts->AddFontFromFileTTF(path.c_str(), px, &cfg, ranges);
        return io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char *>(data), static_cast<int>(size), px, &cfg, ranges);
    };
    const bool segoe = !regular.empty();
    const float k = segoe ? 1.08f : 1.0f;  // Segoe UI is a bit smaller than DejaVu at the same size
    g_font = add(regular, gt4l_font_regular, gt4l_font_regular_size, 15.0f * k);
    g_small = add(regular, gt4l_font_regular, gt4l_font_regular_size, 13.5f * k);
    g_bold = add(bold, gt4l_font_bold, gt4l_font_bold_size, 15.0f * k);
    g_heading = add(bold, gt4l_font_bold, gt4l_font_bold_size, 20.0f * k);
    g_title = add(bold, gt4l_font_bold, gt4l_font_bold_size, 32.0f * k);
    g_play = add(bold, gt4l_font_bold, gt4l_font_bold_size, 24.0f * k);
    io.FontDefault = g_font;
}

// ---- widgets --------------------------------------------------------------------------------
void heading(const char *text) {
    ImGui::PushFont(g_heading);
    ImGui::TextUnformatted(text);
    ImGui::PopFont();
    ImGui::Dummy(ImVec2(0, 6));
}

void label(const char *text) {
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(text);
    ImGui::SameLine(kWidgetX);
    ImGui::SetNextItemWidth(kWidgetW);
}

void help(const char *text) {
    ImGui::SetCursorPosX(kWidgetX);
    ImGui::PushFont(g_small);
    ImGui::PushStyleColor(ImGuiCol_Text, kDim);
    ImGui::PushTextWrapPos(ImGui::GetContentRegionMax().x - 10.0f);
    ImGui::TextUnformatted(text);
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
    ImGui::PopFont();
    ImGui::Dummy(ImVec2(0, 10));
}

bool combo(const char *id, int &value, const char *const *items, int count) {
    bool changed = false;
    value = std::clamp(value, 0, count - 1);
    if (ImGui::BeginCombo(id, items[value])) {
        for (int i = 0; i < count; ++i) {
            if (ImGui::Selectable(items[i], i == value)) value = i, changed = true;
            if (i == value) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    return changed;
}

bool toggle(const char *id, bool &value, const char *on = "On", const char *off = "Off") {
    int v = value ? 1 : 0;
    const char *items[] = {off, on};
    const bool changed = combo(id, v, items, 2);
    value = v == 1;
    return changed;
}

// Coloured box for "not in this build yet" / experimental notes.
void note(const char *id, const ImVec4 &colour, const char *text) {
    ImGui::PushStyleColor(ImGuiCol_Border, colour);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(colour.x * 0.12f, colour.y * 0.12f, colour.z * 0.12f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12, 10));
    ImGui::BeginChild(id, ImVec2(ImGui::GetContentRegionAvail().x - 10.0f, 0),
                      ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding);
    ImGui::PushStyleColor(ImGuiCol_Text, colour);
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextUnformatted(text);
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(2);
    ImGui::Dummy(ImVec2(0, 8));
}

bool red_button(const char *text, ImVec2 size, bool enabled = true) {
    ImGui::PushStyleColor(ImGuiCol_Button, enabled ? ImGui::ColorConvertU32ToFloat4(kRed) : ImVec4(0.25f, 0.26f, 0.30f, 1));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, enabled ? ImGui::ColorConvertU32ToFloat4(kRedHover) : ImVec4(0.25f, 0.26f, 0.30f, 1));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, enabled ? ImGui::ColorConvertU32ToFloat4(kRed) : ImVec4(0.25f, 0.26f, 0.30f, 1));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
    ImGui::BeginDisabled(!enabled);
    const bool pressed = ImGui::Button(text, size);
    ImGui::EndDisabled();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(3);
    return pressed;
}

// ---- input devices ----------------------------------------------------------------------------
struct Device {
    std::string guid, name;
    int index = -1;
    bool wheel = false;
    unsigned vid = 0, pid = 0;
};

std::vector<Device> list_devices() {
    std::vector<Device> out;
    for (int i = 0; i < SDL_NumJoysticks(); ++i) {
        Device d;
        d.index = i;
        char guid[64];
        SDL_JoystickGetGUIDString(SDL_JoystickGetDeviceGUID(i), guid, sizeof guid);
        d.guid = guid;
        const char *n = SDL_JoystickNameForIndex(i);
        d.name = n ? n : "Controller";
        d.vid = SDL_JoystickGetDeviceVendor(i);
        d.pid = SDL_JoystickGetDeviceProduct(i);
        d.wheel = SDL_JoystickGetDeviceType(i) == SDL_JOYSTICK_TYPE_WHEEL || (d.vid == 0x046d && (d.pid & 0xFF00) == 0xC200);
        out.push_back(d);
    }
    return out;
}

// ---- HF8 test (runs on its own thread) -------------------------------------------------------
struct Hf8Test {
    std::atomic<bool> busy{false};
    std::mutex mu;
    std::string message;
    std::thread worker;

    void say(const std::string &m) {
        std::lock_guard<std::mutex> lock(mu);
        message = m;
    }
    std::string text() {
        std::lock_guard<std::mutex> lock(mu);
        return message;
    }
    void start(std::string port, int strength, std::vector<int> motors) {
        if (busy.exchange(true)) return;
        if (worker.joinable()) worker.join();
        worker = std::thread([this, port, strength, motors] {
            std::string p = port;
            if (p.empty() || p == "auto") {
                const auto ports = hf8::list_ports();
                if (ports.empty()) {
                    say("No serial port found. Is the HF8 plugged in and switched on?");
                    busy = false;
                    return;
                }
                p = ports.front();
            }
            hf8::Pad pad;
            if (!pad.open(p)) {
                say(pad.error());
                busy = false;
                return;
            }
            const int speed = std::clamp(strength * 255 / 100, 40, 255);
            for (int m : motors) {
                say(std::string("Testing ") + hf8::motor_name(m) + " on " + p + "...");
                pad.set(m, speed);
                std::this_thread::sleep_for(std::chrono::milliseconds(450));
                pad.set(m, 0);
                std::this_thread::sleep_for(std::chrono::milliseconds(120));
            }
            pad.stop();
            say("Test finished on " + p + ". Each motor should have buzzed once.");
            busy = false;
        });
    }
    ~Hf8Test() {
        if (worker.joinable()) worker.join();
    }
};

// ---- the app --------------------------------------------------------------------------------
enum Page { PagePlay, PageDisplay, PageVr, PageControls, PageVibration, PageOnline, PageUpdates, PageHelp, PageCount };
const char *kPageNames[PageCount] = {"Play", "Display", "VR", "Controls", "Vibration", "Online", "Updates", "Help"};

struct App {
    std::string base;           // install folder
    std::string data;           // settings/logs folder (= base when writable)
    std::string settings_path;
    Settings s;
    std::unique_ptr<Updater> upd;
    int page = PagePlay;
    std::vector<Device> devices;
    SDL_Joystick *monitor = nullptr;
    std::string monitor_guid;
    std::vector<std::string> ports;
    Hf8Test hf8test;

    std::string disc_checked = "\x01";  // path the disc check below belongs to
    gt4l::DiscCheck disc = gt4l::DiscCheck::Missing;
    std::string disc_detail;

    pf::Process game;
    bool game_running = false;
    std::string status;
    ImVec4 status_colour = kDim;
    bool quit_after_game = false;
    SDL_Window *window = nullptr;

    void init(int argc, char **argv) {
        base = pf::exe_dir();
        data = base;
        if (!pf::writable_dir(base)) {
#ifdef _WIN32
            const char *home = std::getenv("LOCALAPPDATA");
            data = pf::join(home ? home : base, "GT4SpecII");
#else
            const char *home = std::getenv("HOME");
            data = pf::join(home ? std::string(home) + "/.config" : base, "gt4-specii");
#endif
            pf::make_dirs(data);
        }
        settings_path = pf::join(data, "settings.ini");
        s.load(settings_path);
        page = std::clamp(s.last_page, 0, PageCount - 1);
        Updater::cleanup(base);
        upd = std::make_unique<Updater>(GT4L_REPO, GT4L_TAG_PREFIX, GT4L_VERSION, base);
        if (s.check_updates) upd->check(s.channel == 1);
        refresh_devices();
        ports = hf8::list_ports();
        for (int i = 1; i < argc; ++i) {
            if (std::strcmp(argv[i], "--play") == 0) quit_after_game = true;
            if (std::strcmp(argv[i], "--updated") == 0) set_status("Updated to v" GT4L_VERSION ". Have fun!", kGood);
        }
        if (status.empty()) set_status("Ready. Settings are saved when you press Play.", kDim);
    }

    void set_status(const std::string &text, ImVec4 colour) {
        status = text;
        status_colour = colour;
    }

    void refresh_devices() {
        devices = list_devices();
        if (monitor && !SDL_JoystickGetAttached(monitor)) {
            SDL_JoystickClose(monitor);
            monitor = nullptr;
            monitor_guid.clear();
        }
    }

    void save() {
        s.last_page = page;
        if (!s.save(settings_path)) set_status("Could not save " + settings_path, kBad);
    }

    void recheck_disc() {
        const std::string iso = gt4l::resolve(s.iso, base);
        if (iso == disc_checked) return;
        disc_checked = iso;
        disc = gt4l::check_disc(iso, disc_detail);
    }

    void play() {
        save();
        const gt4l::Launch L = gt4l::build_launch(s, base);
        if (!L.problems.empty()) {
            set_status(L.problems.front(), kBad);
            page = PagePlay;
            return;
        }
        recheck_disc();
        if (disc != gt4l::DiscCheck::SpecII110) {
            set_status(disc_detail, kBad);
            page = PagePlay;
            return;
        }
        const std::string elf = gt4l::resolve(s.elf, base);
        if (!pf::exists(elf)) {
            std::string error;
            if (!gt4l::make_core_elf(gt4l::resolve(s.iso, base), elf, error)) {
                set_status(error, kBad);
                page = PagePlay;
                return;
            }
        }
        const std::string logs = pf::join(data, "logs");
        pf::make_dirs(logs);
        const std::string log = pf::join(logs, "play.log");
        if (pf::exists(log)) pf::rename_path(log, pf::join(logs, "play.previous.log"));
        std::string error;
        if (!pf::spawn(L.argv, L.env, log, base, game, error)) {
            set_status(error, kBad);
            return;
        }
        game_running = true;
        set_status("Gran Turismo 4 Spec II is running...", kGood);
        SDL_MinimizeWindow(window);
    }

    void poll_game() {
        if (!game_running) return;
        int code = 0;
        if (pf::running(game, code)) return;
        game_running = false;
        if (quit_after_game) {
            SDL_Event q{};
            q.type = SDL_QUIT;
            SDL_PushEvent(&q);
            return;
        }
        SDL_RestoreWindow(window);
        SDL_RaiseWindow(window);
        if (code == 0) set_status("The game was closed. Ready.", kDim);
        else set_status("The game stopped with an error (code " + std::to_string(code) + "). Help > Open the last log.", kBad);
    }

    // ---------- frame ----------
    void draw() {
        ImGuiIO &io = ImGui::GetIO();
        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(io.DisplaySize);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::Begin("root", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                         ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse);
        ImGui::PopStyleVar();
        draw_header(io.DisplaySize.x);
        const float mid = io.DisplaySize.y - kHeaderH - kBottomH;
        ImGui::SetCursorPos(ImVec2(0, kHeaderH));
        draw_nav(mid);
        ImGui::SetCursorPos(ImVec2(kNavW, kHeaderH));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(32, 22));
        ImGui::BeginChild("page", ImVec2(io.DisplaySize.x - kNavW, mid), ImGuiChildFlags_AlwaysUseWindowPadding);
        switch (page) {
        case PagePlay: page_play(); break;
        case PageDisplay: page_display(); break;
        case PageVr: page_vr(); break;
        case PageControls: page_controls(); break;
        case PageVibration: page_vibration(); break;
        case PageOnline: page_online(); break;
        case PageUpdates: page_updates(); break;
        case PageHelp: page_help(); break;
        }
        ImGui::EndChild();
        ImGui::PopStyleVar();
        draw_bottom(io.DisplaySize.x, io.DisplaySize.y);
        ImGui::End();
    }

    void draw_header(float w) {
        ImDrawList *dl = ImGui::GetWindowDrawList();
        const ImVec2 o = ImGui::GetWindowPos();
        dl->AddRectFilledMultiColor(o, ImVec2(o.x + w, o.y + kHeaderH), rgb(30, 33, 42), rgb(22, 24, 31), rgb(14, 15, 20), rgb(18, 20, 26));
        // GT4 cover art as the banner background (the texture is the embedded BMP, drawn by the
        // SDL renderer backend). A dark gradient keeps the title text readable over it.
        if (g_banner_tex) {
            dl->AddImage((ImTextureID)(intptr_t)g_banner_tex, o, ImVec2(o.x + w, o.y + kHeaderH), ImVec2(0, 0), ImVec2(1, 1));
            dl->AddRectFilledMultiColor(o, ImVec2(o.x + w, o.y + kHeaderH),
                                        rgb(8, 9, 13, 150), rgb(8, 9, 13, 60), rgb(8, 9, 13, 190), rgb(8, 9, 13, 120));
        }
        // Diagonal racing stripes at the right, like the GT5 launcher's banner.
        const float x0 = o.x + w - 420.0f, y0 = o.y, y1 = o.y + kHeaderH;
        const struct { float dx, width; ImU32 col; } stripes[] = {
            {0, 26, rgb(120, 22, 30, 150)}, {40, 26, rgb(170, 26, 36, 170)}, {80, 26, kBlue & 0xAAFFFFFF}, {120, 26, rgb(55, 60, 75, 120)}};
        for (const auto &st : stripes) {
            const float a = x0 + st.dx + 140.0f;
            dl->AddQuadFilled(ImVec2(a, y1), ImVec2(a + st.width, y1), ImVec2(a + st.width + 140.0f, y0), ImVec2(a + 140.0f, y0), st.col);
        }
        dl->AddRectFilled(ImVec2(o.x, y1 - 3), ImVec2(o.x + w, y1), kRed);
        dl->AddText(g_title, g_title->FontSize, ImVec2(o.x + 36, o.y + 42), rgb(245, 246, 248), "GRAN TURISMO 4");
        // Subtitle on a dark plate so it stays readable over the cover art's bright areas.
        {
            const ImVec2 t = ImVec2(o.x + 34, o.y + 84);
            const ImVec2 b = ImVec2(t.x + 190, t.y + 26);
            dl->AddRectFilled(t, b, rgb(0, 0, 0, 170));
            dl->AddText(g_font, g_font->FontSize * 1.1f, ImVec2(o.x + 38, o.y + 88), rgb(255, 255, 255), "Spec II  \xC2\xB7  PC & VR");
        }
        const std::string ver = "Version: v" GT4L_VERSION;
        const ImVec2 vs = g_font->CalcTextSizeA(g_font->FontSize, FLT_MAX, 0, ver.c_str());
        dl->AddText(g_font, g_font->FontSize, ImVec2(o.x + w - vs.x - 36, o.y + 24), rgb(190, 194, 202), ver.c_str());
    }

    void draw_nav(float h) {
        ImDrawList *dl = ImGui::GetWindowDrawList();
        const ImVec2 o = ImGui::GetCursorScreenPos();
        dl->AddRectFilled(o, ImVec2(o.x + kNavW, o.y + h), kNavBg);
        const float item_h = 46.0f;
        const Updater::Snapshot snap = upd->snapshot();
        for (int i = 0; i < PageCount; ++i) {
            ImGui::SetCursorScreenPos(ImVec2(o.x, o.y + 10.0f + i * item_h));
            ImGui::PushID(i);
            if (ImGui::InvisibleButton("nav", ImVec2(kNavW, item_h))) {
                page = i;
                if (i == PageControls) refresh_devices();
                if (i == PageVibration) ports = hf8::list_ports();
            }
            const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
            if (page == i) dl->AddRectFilled(a, b, kNavSel);
            else if (ImGui::IsItemHovered()) dl->AddRectFilled(a, b, kNavHover);
            ImFont *f = page == i ? g_bold : g_font;
            const float fs = f->FontSize * 1.05f;
            dl->AddText(f, fs, ImVec2(a.x + 22, a.y + (item_h - fs) * 0.5f), page == i ? rgb(250, 250, 252) : rgb(200, 204, 212),
                        kPageNames[i]);
            if (i == PageUpdates && snap.state == Updater::State::Available)
                dl->AddCircleFilled(ImVec2(b.x - 24, (a.y + b.y) * 0.5f), 5.0f, kRed);
            ImGui::PopID();
        }
    }

    void draw_bottom(float w, float h) {
        ImDrawList *dl = ImGui::GetWindowDrawList();
        const ImVec2 o = ImGui::GetWindowPos();
        const float y = o.y + h - kBottomH;
        dl->AddRectFilled(ImVec2(o.x, y), ImVec2(o.x + w, o.y + h), rgb(27, 30, 37));
        dl->AddLine(ImVec2(o.x, y), ImVec2(o.x + w, y), rgb(40, 44, 53));
        ImGui::SetCursorPos(ImVec2(30, h - kBottomH * 0.5f - ImGui::GetTextLineHeight() * 0.5f));
        ImGui::PushStyleColor(ImGuiCol_Text, status_colour);
        ImGui::PushTextWrapPos(w - 300);
        ImGui::TextUnformatted(status.c_str());
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
        ImGui::SetCursorPos(ImVec2(w - 258, h - kBottomH + 15));
        ImGui::PushFont(g_play);
        if (game_running) {
            if (red_button("RUNNING", ImVec2(228, 56), false)) {}
        } else if (red_button("PLAY", ImVec2(228, 56))) {
            play();
        }
        ImGui::PopFont();
    }

    // ---------- pages ----------
    void page_play() {
        heading("Play");
        const gt4l::Launch L = gt4l::build_launch(s, base);

        label("Your game");
        ImGui::SetNextItemWidth(kWidgetW + 140);
        ImGui::InputTextWithHint("##iso", "Gran Turismo 4 Spec II 1.10 .iso", &s.iso);
        ImGui::SameLine();
        if (ImGui::Button("Browse...")) {
            const std::string start = s.iso.empty() ? base : pf::parent_dir(gt4l::resolve(s.iso, base));
            const std::string picked = pf::pick_file("Choose your GT4 Spec II 1.10 disc image", "Disc images", {"*.iso", "*.ISO"}, start);
            if (!picked.empty()) {
                s.iso = picked;
                save();
            }
        }
        recheck_disc();
        if (disc != gt4l::DiscCheck::Missing) {
            ImGui::SetCursorPosX(kWidgetX);
            ImGui::PushTextWrapPos(ImGui::GetContentRegionMax().x - 10.0f);
            ImGui::TextColored(disc == gt4l::DiscCheck::SpecII110 ? kGood : kBad, "%s", disc_detail.c_str());
            ImGui::PopTextWrapPos();
        }
        help("The disc image of your own Gran Turismo 4 (US) with the Spec II 1.10 mod applied (the official patch "
             "from the Spec II team). It stays where it is: the launcher only remembers where it is, and reads the game "
             "program from it once at the first start.");

        label("Ready to race?");
        if (L.problems.empty() && disc == gt4l::DiscCheck::SpecII110) {
            ImGui::TextColored(kGood, "Yes: everything is in place.");
        } else if (L.problems.empty()) {
            ImGui::TextColored(kWarn, "Not yet: see the disc image above.");
        } else {
            ImGui::BeginGroup();
            for (const auto &p : L.problems) {
                ImGui::PushTextWrapPos(ImGui::GetContentRegionMax().x - 10.0f);
                ImGui::TextColored(kWarn, "%s", p.c_str());
                ImGui::PopTextWrapPos();
            }
            ImGui::EndGroup();
        }
        ImGui::Dummy(ImVec2(0, 10));

        label("Memory cards");
        if (ImGui::Button("Open the memory card folder")) {
            const std::string dir = pf::parent_dir(gt4l::resolve(s.memcard1, base));
            pf::make_dirs(dir);
            pf::open_folder(dir);
        }
        help("Your GT4 saves (memcards/card1.ps2). A new card is empty: the game offers to format it the first time.");

        const Updater::Snapshot snap = upd->snapshot();
        if (snap.state == Updater::State::Available) {
            ImGui::Dummy(ImVec2(0, 4));
            note("updnote", kWarn, ("A new version is out: v" + snap.latest.version + ". See the Updates page.").c_str());
        }

        heading("Quick setup");
        label("Window");
        const char *modes[] = {"Window", "Full screen"};
        if (combo("##qmode", s.window_mode, modes, 2)) save();
        ImGui::Dummy(ImVec2(0, 4));
        label("Steering wheel");
        ImGui::TextUnformatted(wheel_summary().c_str());
        ImGui::Dummy(ImVec2(0, 4));
        label("Multiplayer");
        ImGui::TextUnformatted(s.online ? ("On, room " + s.room).c_str() : "Off (Online page)");
    }

    std::string wheel_summary() {
        if (s.wheel == "off") return "Off";
        for (const auto &d : devices)
            if ((s.wheel == "auto" && d.wheel) || d.guid == s.wheel) return d.name + (s.wheel == "auto" ? " (found)" : "");
        return s.wheel == "auto" ? "Auto (no wheel plugged in)" : s.wheel_name + " (not plugged in)";
    }

    void page_display() {
        heading("Display");
        const char *modes[] = {"Window", "Full screen (borderless)"};
        label("Window");
        combo("##mode", s.window_mode, modes, 2);
        help("Full screen covers the whole monitor. Alt+Enter or F11 switch while playing.");

        std::vector<const char *> sizes;
        for (const auto &ws : gt4l::kWindowSizes) sizes.push_back(ws.label);
        label("Window size");
        combo("##size", s.window_size, sizes.data(), static_cast<int>(sizes.size()));
        help("The size the window opens at (window mode only). You can still drag it bigger or maximize it.");

        const char *shapes[] = {"4:3 (as on a PS2 with a TV)", "16:9 widescreen"};
        int shape = s.widescreen ? 1 : 0;
        label("Screen shape");
        if (combo("##shape", shape, shapes, 2)) s.widescreen = shape == 1;
        help("The shape of the picture. For 16:9, also switch GT4's own screen option in the game's Options to wide.");

        const char *scales[] = {"Native (PS2: 640 x 448)", "2x (1280 x 896)", "3x (1920 x 1344)"};
        int scale = s.scale - 1;
        label("Resolution");
        ImGui::BeginDisabled(!GT4L_GPU_RENDERER);
        if (combo("##scale", scale, scales, 3)) s.scale = scale + 1;
        ImGui::EndDisabled();
        help(GT4L_GPU_RENDERER ? "How sharp the game is drawn. Higher needs a faster graphics card."
                               : "Sharper drawing needs the graphics-card renderer, which this build doesn't have yet: "
                                 "the game is drawn at the PS2's own resolution and scaled to the window.");

        const char *filters[] = {"Smooth", "Sharp pixels"};
        int filter = s.smooth ? 0 : 1;
        label("Picture scaling");
        if (combo("##filter", filter, filters, 2)) s.smooth = filter == 0;
        help("Smooth blends the PS2 picture when it is stretched to your window; Sharp keeps hard pixel edges.");

        label("Deinterlacing");
        toggle("##deint", s.deinterlace);
        help("On removes the PS2's line flicker. Off shows the picture exactly as the game sends it.");

        label("Sun glare");
        toggle("##flares", s.hide_flares, "Hidden", "Shown (as on the PS2)");
        help("The lens flares of the sun. Hiding them also makes races a little faster.");

        // Upscaling (like GT5 recomp launcher: DLSS, FSR, XeSS)
        ImGui::Separator();
        heading("Upscaling");
        const char *aa_options[] = {"Off", "SMAA", "DLSS: Quality", "DLSS: Balanced", "DLSS: Performance", "DLSS: Ultra Performance", "DLAA", "FSR: Native AA", "FSR: Quality", "FSR: Balanced", "FSR: Performance"};
        const char *aa_values[] = {"", "smaa", "dlss_q", "dlss_b", "dlss_p", "dlss_u", "dlaa", "fsr_aa", "fsr_q", "fsr_b", "fsr_p"};
        label("Anti-aliasing");
        int aa_idx = 0;
        for (int i = 0; i < 11; ++i) if (s.aa == aa_values[i]) { aa_idx = i; break; }
        if (combo("##aa", aa_idx, aa_options, 11)) s.aa = aa_values[aa_idx];
        help("DLSS needs an NVIDIA RTX card. FSR works on any GPU. SMAA is a simple post-process AA.");

        const char *res_options[] = {"Auto", "240p", "360p", "480p", "540p", "720p", "1080p", "1440p", "2160p (4K)"};
        const char *res_values[] = {"", "240", "360", "480", "540", "720", "1080", "1440", "2160"};
        label("Resolution target");
        int res_idx = 0;
        for (int i = 0; i < 9; ++i) if (s.res_target == res_values[i]) { res_idx = i; break; }
        if (combo("##restgt", res_idx, res_options, 9)) s.res_target = res_values[res_idx];
        help("The resolution the game is drawn at before upscaling. Lower is faster.");

        const char *fg_options[] = {"Off", "DLSS Frame Gen", "FSR Frame Gen", "LSSS"};
        const char *fg_values[] = {"", "dlss", "fsr", "lsss"};
        label("Frame generation");
        int fg_idx = 0;
        for (int i = 0; i < 4; ++i) if (s.fg_method == fg_values[i]) { fg_idx = i; break; }
        if (combo("##fg", fg_idx, fg_options, 4)) s.fg_method = fg_values[fg_idx];
        help("Frame generation needs DLSS 3 (RTX 40 series) or FSR 3. LSSS is experimental.");

        label("Fill rate");
        bool fill_on = !s.fill.empty();
        if (toggle("##fill", fill_on)) s.fill = fill_on ? "on" : "";
        help("On reduces the fill rate for more performance. Off shows the picture exactly as the game sends it.");

        // Textures
        ImGui::Separator();
        heading("Textures");
        label("Texture source");
        bool hd = s.textures != 0;
        if (toggle("##textures", hd, "Standard (from the disc image)", "HD texture pack (if installed)"))
            s.textures = hd ? 1 : 0;
        help("Standard uses the game's own textures. Switch back to Standard any time; an HD texture pack must be installed separately.");
    }

    void page_vr() {
        heading("VR");
        note("vrnote", kWarn,
             "PC VR is not in this build yet. It will run through OpenXR: SteamVR headsets, Meta Quest with Link or Air "
             "Link, Pico through Pico Connect / Streaming Assistant, or Virtual Desktop. Your choices here are saved now and "
             "used as soon as the VR build is out.");
        label("VR mode");
        toggle("##vr", s.vr, "On: play in the headset", "Off: play on the monitor");
        help("On starts the game in your PC VR headset. The game appears on a big screen in front of you, like on the "
             "Quest version.");
        ImGui::BeginDisabled(!s.vr);
        const char *views[] = {"Curved 3D screen", "Flat screen"};
        label("View");
        combo("##view", s.vr_view, views, 2);
        help("Curved 3D: the picture wraps around you and the race has depth (3D). Flat: a plain cinema screen.");
        label("Screen distance");
        ImGui::SliderFloat("##dist", &s.vr_distance, 1.0f, 8.0f, "%.1f m");
        help("How far away the screen hangs. 3.0 m is the Quest version's default.");
        label("Screen size");
        ImGui::SliderInt("##vsize", &s.vr_size, 50, 200, "%d %%");
        help("100 % fills about the same part of your view as on the Quest version.");
        label("3D depth");
        ImGui::SliderInt("##depth", &s.vr_depth, 0, 200, "%d %%");
        help("How strong the 3D effect is in races. 0 % = flat picture.");
        label("Play position");
        toggle("##seated", s.vr_seated, "Seated (cockpit / wheel)", "Standing");
        help("Seated puts the screen at the height of a driver's eyes. Hold the headset's menu button to re-centre.");
        ImGui::EndDisabled();
    }

    void page_controls() {
        heading("Steering wheel");
        note("wheelnote", kWarn,
             "Wheel driving in the PC game is still being built. The launcher already finds your wheel and shows its "
             "inputs below; steering, pedals and force feedback reach the game in an upcoming update. A gamepad works now.");
        // device list: Auto, Off, every controller
        std::vector<std::string> names = {"Auto: the first wheel found", "Off: no wheel"};
        std::vector<std::string> ids = {"auto", "off"};
        bool chosen_present = s.wheel == "auto" || s.wheel == "off";
        for (const auto &d : devices) {
            char buf[256];
            std::snprintf(buf, sizeof buf, "%s%s  [%04x:%04x]", d.name.c_str(), d.wheel ? " (wheel)" : "", d.vid, d.pid);
            names.push_back(buf);
            ids.push_back(d.guid);
            chosen_present |= d.guid == s.wheel;
        }
        if (!chosen_present) {
            names.push_back(s.wheel_name + " (not plugged in)");
            ids.push_back(s.wheel);
        }
        int sel = 0;
        for (std::size_t i = 0; i < ids.size(); ++i)
            if (ids[i] == s.wheel) sel = static_cast<int>(i);
        std::vector<const char *> items;
        for (const auto &n : names) items.push_back(n.c_str());
        label("Wheel");
        if (combo("##wheel", sel, items.data(), static_cast<int>(items.size()))) {
            s.wheel = ids[sel];
            for (const auto &d : devices)
                if (d.guid == s.wheel) s.wheel_name = d.name;
        }
        ImGui::SameLine();
        if (ImGui::Button("Refresh")) refresh_devices();
        help("The game sees your wheel as a Logitech Driving Force Pro (900 degrees), the wheel GT4 was made for. "
             "Logitech G920 / G29 / G923, Thrustmaster and Fanatec wheels are found by themselves.");

        label("Rotation");
        ImGui::SliderInt("##range", &s.wheel_range, 180, 1080, "%d\xC2\xB0");
        help("900\xC2\xB0 matches GT4's Driving Force Pro. Set the same in your wheel's own software (G HUB, ...).");
        label("Force feedback");
        ImGui::SliderInt("##ffb", &s.wheel_ffb, 0, 100, "%d %%");
        help("How strong the game's steering forces are. 0 % = off.");
        label("Force direction");
        toggle("##ffbinv", s.wheel_ffb_invert, "Reversed", "Normal");
        help("Use Reversed if the wheel pulls away from the centre instead of towards it.");
        label("Dead zone");
        ImGui::SliderInt("##dz", &s.wheel_deadzone, 0, 20, "%d %%");
        help("A small range around the centre that does nothing. 0 % for most wheels.");
        label("Pedals");
        const char *pedals[] = {"Separate (throttle and brake each on their own)", "Combined (one axis, older wheels)"};
        int ped = s.wheel_combined_pedals ? 1 : 0;
        if (combo("##ped", ped, pedals, 2)) s.wheel_combined_pedals = ped == 1;
        help("Combined is for wheels whose pedals share one axis (throttle one way, brake the other).");
        label("Default spring");
        ImGui::SliderInt("##spring", &s.wheel_spring, 0, 100, "%d %%");
        help("How strongly the game's own return-to-centre spring pulls the wheel back. 0 % = off.");
        label("Axes");
        help("If steering or a pedal does nothing, check the Live input below: the game reads the axis you pick here. "
             "Most wheels need nothing changed.");
        const int n_ax = s.wheel_combined_pedals ? 1 : 2;
        for (int a = 0; a < n_ax; ++a) {
            int &axis = a == 0 ? s.wheel_axis_steer : (s.wheel_combined_pedals ? s.wheel_axis_throttle : s.wheel_axis_brake);
            const char *what = a == 0 ? "Steering axis" : (s.wheel_combined_pedals ? "Pedal axis" : "Brake axis");
            label(what);
            int v = std::clamp(axis, 0, 15);
            if (ImGui::InputInt(("##axis" + std::to_string(a)).c_str(), &v)) axis = std::clamp(v, 0, 15);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("The axis number shown in Live input below.");
        }
        toggle("##wheeltrace", s.wheel_trace, "Show force commands", "Hide");
        help("Show force commands writes every force feedback command the game sends to the log. For debugging only.");

        draw_input_monitor();

        heading("Gamepad");
        label("Rumble");
        ImGui::SliderInt("##rumble", &s.pad_rumble, 0, 100, "%d %%");
        help("Vibration of an Xbox / PlayStation pad. 0 % = off.");
    }

    void draw_input_monitor() {
        const Device *dev = nullptr;
        for (const auto &d : devices)
            if ((s.wheel == "auto" && d.wheel) || d.guid == s.wheel) {
                dev = &d;
                break;
            }
        label("Live input");
        if (!dev) {
            ImGui::TextColored(kDim, "No wheel to show. Plug it in and press Refresh.");
            ImGui::Dummy(ImVec2(0, 10));
            return;
        }
        if (monitor_guid != dev->guid) {
            if (monitor) SDL_JoystickClose(monitor);
            monitor = SDL_JoystickOpen(dev->index);
            monitor_guid = monitor ? dev->guid : "";
        }
        if (!monitor) {
            ImGui::TextColored(kBad, "Can't open %s", dev->name.c_str());
            return;
        }
        ImGui::BeginGroup();
        const int axes = std::min(SDL_JoystickNumAxes(monitor), 6);
        static const char *axis_names[] = {"Steering", "Axis 2", "Axis 3", "Axis 4", "Axis 5", "Axis 6"};
        for (int a = 0; a < axes; ++a) {
            const float v = (SDL_JoystickGetAxis(monitor, a) + 32768.0f) / 65535.0f;
            ImGui::ProgressBar(v, ImVec2(kWidgetW, 14), "");
            ImGui::SameLine();
            ImGui::PushFont(g_small);
            ImGui::TextColored(kDim, "%s", axis_names[a]);
            ImGui::PopFont();
        }
        // Axis numbers as the game reads them: the axes the wheel page picks.
        std::string axis_line;
        const int pick[3] = {s.wheel_axis_steer, s.wheel_axis_throttle, s.wheel_axis_brake};
        const char *what[3] = {"steer", "throttle", "brake"};
        for (int k = 0; k < 3; ++k) {
            const char *used = (k == 0 || (!s.wheel_combined_pedals && k == 2)) ? "" : " (unused)";
            axis_line += (axis_line.empty() ? "" : ", ") + std::string(what[k]) + " = axis " + std::to_string(pick[k]) + used;
        }
        ImGui::PushFont(g_small);
        ImGui::TextColored(kDim, "%s", axis_line.c_str());
        ImGui::PopFont();
        std::string pressed;
        for (int b = 0; b < SDL_JoystickNumButtons(monitor); ++b)
            if (SDL_JoystickGetButton(monitor, b)) pressed += (pressed.empty() ? "" : ", ") + std::to_string(b + 1);
        ImGui::PushFont(g_small);
        ImGui::TextColored(kDim, "Buttons pressed: %s", pressed.empty() ? "none" : pressed.c_str());
        ImGui::PopFont();
        ImGui::EndGroup();
        help("Turn the wheel and press the pedals: the bars move when the launcher sees your wheel.");
    }

    void page_vibration() {
        heading("Haptic seat pad (Next Level Racing HF8)");
        note("hf8note", kWarn,
             "The Test button below already drives your HF8. In-race effects (engine, kerbs, impacts, gear shifts, "
             "braking) arrive with an upcoming update; your choices are saved now.");
        label("HF8 pad");
        toggle("##hf8", s.hf8, "On", "Off");
        help("The HF8 connects with USB and shows up as a serial (COM) port. Close Next Level Racing's own HF8 software "
             "first: only one program can use the pad at a time.");
        ImGui::BeginDisabled(!s.hf8);
        std::vector<std::string> names = {"Auto: the first serial port"};
        std::vector<std::string> ids = {"auto"};
        bool present = s.hf8_port == "auto";
        for (const auto &p : ports) {
            names.push_back(p);
            ids.push_back(p);
            present |= p == s.hf8_port;
        }
        if (!present) {
            names.push_back(s.hf8_port + " (not found)");
            ids.push_back(s.hf8_port);
        }
        int sel = 0;
        for (std::size_t i = 0; i < ids.size(); ++i)
            if (ids[i] == s.hf8_port) sel = static_cast<int>(i);
        std::vector<const char *> items;
        for (const auto &n : names) items.push_back(n.c_str());
        label("Port");
        if (combo("##port", sel, items.data(), static_cast<int>(items.size()))) s.hf8_port = ids[sel];
        ImGui::SameLine();
        if (ImGui::Button("Refresh##ports")) ports = hf8::list_ports();
        help(pf::kWindows ? "Windows' Device Manager shows the HF8's port under Ports (COM & LPT)."
                          : "Usually /dev/ttyACM0. If it can't be opened, add yourself to the 'dialout' group and log in again.");
        label("Strength");
        ImGui::SliderInt("##hstr", &s.hf8_strength, 0, 100, "%d %%");
        help("Overall strength of every effect.");

        label("Effects");
        ImGui::BeginGroup();
        ImGui::Checkbox("Engine (revs)", &s.hf8_engine);
        ImGui::Checkbox("Road and kerbs", &s.hf8_road);
        ImGui::Checkbox("Impacts", &s.hf8_impact);
        ImGui::Checkbox("Gear shifts", &s.hf8_shift);
        ImGui::Checkbox("Braking and wheel lock", &s.hf8_brake);
        ImGui::EndGroup();
        ImGui::Dummy(ImVec2(0, 8));
        label("Zones");
        ImGui::BeginGroup();
        ImGui::Checkbox("Thighs", &s.hf8_thighs);
        ImGui::Checkbox("Seat", &s.hf8_seat);
        ImGui::Checkbox("Back", &s.hf8_back);
        ImGui::Checkbox("Shoulders", &s.hf8_shoulders);
        ImGui::EndGroup();
        help("Where on the pad the effects are felt. Left/right follow the car's movement (e.g. kerbs on one side).");

        label("Test");
        ImGui::BeginDisabled(hf8test.busy);
        if (ImGui::Button("Test every motor")) hf8test.start(s.hf8_port, s.hf8_strength, {0, 1, 2, 3, 4, 5, 6, 7});
        ImGui::SameLine();
        if (ImGui::Button("Left")) hf8test.start(s.hf8_port, s.hf8_strength, {1, 3, 5, 7});
        ImGui::SameLine();
        if (ImGui::Button("Right")) hf8test.start(s.hf8_port, s.hf8_strength, {0, 2, 4, 6});
        ImGui::EndDisabled();
        const std::string msg = hf8test.text();
        if (!msg.empty()) {
            ImGui::SetCursorPosX(kWidgetX);
            ImGui::TextColored(msg.find("cannot") != std::string::npos || msg.find("No ") == 0 ? kBad : kDim, "%s", msg.c_str());
        }
        help("Each motor buzzes once in turn: thighs, seat, back, shoulders (right, then left).");
        ImGui::EndDisabled();

        heading("Gamepad vibration");
        label("Rumble");
        ImGui::SliderInt("##rumble2", &s.pad_rumble, 0, 100, "%d %%");
        help("Vibration of an Xbox / PlayStation pad (also on the Controls page).");
    }

    void page_online() {
        heading("Online multiplayer");
        note("netnote", kWarn,
             "Experimental. With multiplayer on, Spec II's hidden \"Multi-LAN Race\" comes back in Arcade mode and the game's "
             "network adapter is connected to the Portroyale race server, so everyone in the same room is on one LAN. "
             "Known problem: starting a Multi-LAN race in Spec II still stops on the loading screen. A fix is being worked on.");
        label("Multiplayer");
        toggle("##online", s.online, "On", "Off");
        help("Off: the game plays offline, exactly like the Spec II mod on a PS2.");
        ImGui::BeginDisabled(!s.online);
        label("Your name");
        ImGui::InputText("##nick", &s.nickname);
        help("Shown to the other players.");
        label("Room");
        if (ImGui::InputText("##room", &s.room, ImGuiInputTextFlags_CharsUppercase | ImGuiInputTextFlags_CharsNoBlank)) {
            std::string clean;
            for (char c : s.room)
                if (std::isalnum(static_cast<unsigned char>(c)) && clean.size() < 8) clean += c;
            s.room = clean;
        }
        help("Up to 8 letters or digits. Everyone who types the same room races together; pick one with your friends.");
        label("Server");
        ImGui::InputText("##server", &s.server);
        help("The Portroyale race server. Only change it if you run your own relay (host or host:port).");
        label("Network ID");
        ImGui::TextColored(kDim, "%s", s.net_id.c_str());
        help("Made once for this install; it gives your PC its own network address in the game.");
        ImGui::EndDisabled();

        heading("How to race");
        ImGui::PushTextWrapPos(ImGui::GetContentRegionMax().x - 10.0f);
        ImGui::TextColored(kDim, "%s", "Step-by-step instructions come with the update that makes Multi-LAN races start.");
        ImGui::PopTextWrapPos();
    }

    void page_updates() {
        const Updater::Snapshot snap = upd->snapshot();
        heading("Updates");
        label("Your version");
        ImGui::Text("v%s", GT4L_VERSION);
        ImGui::Dummy(ImVec2(0, 4));
        label("Newest version");
        if (!snap.latest.version.empty())
            ImGui::Text("v%s  (%s)", snap.latest.version.c_str(), snap.latest.published.c_str());
        else
            ImGui::TextColored(kDim, "%s", snap.state == Updater::State::Checking ? "checking..." : "-");
        ImGui::Dummy(ImVec2(0, 4));

        label("Status");
        const ImVec4 col = snap.state == Updater::State::Failed      ? kBad
                           : snap.state == Updater::State::Available ? kWarn
                           : snap.state == Updater::State::UpToDate || snap.state == Updater::State::Done ? kGood
                                                                                                         : kDim;
        ImGui::PushTextWrapPos(ImGui::GetContentRegionMax().x - 10.0f);
        ImGui::TextColored(col, "%s", snap.message.empty() ? "Not checked yet." : snap.message.c_str());
        ImGui::PopTextWrapPos();
        if (snap.state == Updater::State::Downloading) {
            ImGui::SetCursorPosX(kWidgetX);
            ImGui::ProgressBar(snap.progress, ImVec2(kWidgetW, 18));
        }
        ImGui::Dummy(ImVec2(0, 6));

        const bool busy = snap.state == Updater::State::Checking || snap.state == Updater::State::Downloading ||
                          snap.state == Updater::State::Verifying || snap.state == Updater::State::Installing;
        ImGui::SetCursorPosX(kWidgetX);
        ImGui::BeginDisabled(busy || game_running);
        if (ImGui::Button("Check now")) upd->check(s.channel == 1);
        ImGui::SameLine();
        if (red_button("Update now", ImVec2(140, 0), snap.state == Updater::State::Available && !busy && !game_running)) {
            save();
            upd->install();
        }
        ImGui::EndDisabled();
        if (!snap.checked_at.empty()) {
            ImGui::SameLine();
            ImGui::PushFont(g_small);
            ImGui::TextColored(kDim, "checked %s", snap.checked_at.c_str());
            ImGui::PopFont();
        }
        help("Update now downloads the new version, checks it, swaps the program files and restarts the launcher. "
             "Your settings, memory cards and disc image are kept; the previous game program stays as ps2run.previous.");

        const char *channels[] = {"Stable: tested releases", "Test: every new build"};
        label("Channel");
        if (combo("##chan", s.channel, channels, 2)) {
            save();
            upd->check(s.channel == 1);
        }
        help("Test builds come first and may have new problems.");
        label("Check at start");
        toggle("##autocheck", s.check_updates, "Yes", "No");
        help("Looks for a new version every time the launcher opens (a few KB from GitHub).");

        if (!snap.latest.notes.empty()) {
            heading(("What's new in v" + snap.latest.version).c_str());
            ImGui::PushTextWrapPos(ImGui::GetContentRegionMax().x - 10.0f);
            ImGui::TextUnformatted(snap.latest.notes.c_str());
            ImGui::PopTextWrapPos();
            ImGui::Dummy(ImVec2(0, 8));
        }
        if (snap.history.size() > 1) {
            heading("Earlier versions");
            for (std::size_t i = 1; i < snap.history.size() && i < 12; ++i) {
                const auto &r = snap.history[i];
                ImGui::Text("v%s", r.version.c_str());
                ImGui::SameLine(120);
                ImGui::TextColored(kDim, "%s%s", r.published.c_str(), r.prerelease ? "  (test)" : "");
            }
        }
        ImGui::Dummy(ImVec2(0, 6));
        if (ImGui::Button("All releases on GitHub")) pf::open_url("https://github.com/" GT4L_REPO "/releases");
    }

    void page_help() {
        heading("Help");
        label("Logs");
        if (ImGui::Button("Open the last log")) {
            const std::string log = pf::join(pf::join(data, "logs"), "play.log");
            if (pf::exists(log)) pf::open_url(log);
            else set_status("No log yet: it is written while the game runs.", kWarn);
        }
        ImGui::SameLine();
        if (ImGui::Button("Open the logs folder")) {
            pf::make_dirs(pf::join(data, "logs"));
            pf::open_folder(pf::join(data, "logs"));
        }
        help("logs/play.log is what the game printed last time (play.previous.log the time before). Attach it when you "
             "report a problem.");
        label("Report a problem");
        if (ImGui::Button("Open the issue form")) pf::open_url("https://github.com/" GT4L_REPO "/issues/new");
        help("Say what you did, what happened, and attach logs/play.log. Never attach the game's ISO or BIOS files.");
        label("Install folder");
        if (ImGui::Button("Open")) pf::open_folder(base);
        help(base.c_str());
        label("Website");
        if (ImGui::Button("portroyale.online")) pf::open_url("https://portroyale.online");
        help("News, the Quest version and the other ports.");

        heading("Keys in the game");
        ImGui::PushTextWrapPos(ImGui::GetContentRegionMax().x - 10.0f);
        ImGui::TextUnformatted("An Xbox or PlayStation pad works as the PS2 pad. Full screen: F11 or Alt+Enter.");
        ImGui::PopTextWrapPos();

        heading("About");
        ImGui::PushFont(g_small);
        ImGui::PushTextWrapPos(ImGui::GetContentRegionMax().x - 10.0f);
        ImGui::TextColored(kDim, "%s",
                           "Gran Turismo 4 Spec II for PC, by Sgt.Bilko (portroyale.online). The game's program code is included in "
                           "statically recompiled form; all game data comes from your own disc image. Spec II is the mod by "
                           "the Spec II team; Gran Turismo is a trademark "
                           "of Sony Interactive Entertainment. Built with SDL2 (zlib licence), Dear ImGui (MIT) and DejaVu "
                           "fonts (free licence); see the licenses folder.");
        ImGui::PopTextWrapPos();
        ImGui::PopFont();
    }
};

}  // namespace

int main(int argc, char **argv) {
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK | SDL_INIT_GAMECONTROLLER) != 0) {
        std::fprintf(stderr, "SDL: %s\n", SDL_GetError());
        return 1;
    }
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");
    SDL_Window *window = SDL_CreateWindow("Gran Turismo 4 Spec II \xE2\x80\x94 PC", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                          1000, 690, SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    if (!window) {
        std::fprintf(stderr, "SDL: %s\n", SDL_GetError());
        return 1;
    }
    SDL_SetWindowMinimumSize(window, 900, 600);
    SDL_Renderer *renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!renderer) renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    if (!renderer) {
        std::fprintf(stderr, "SDL: %s\n", SDL_GetError());
        return 1;
    }
    // Banner texture from the embedded BMP (GT4 cover art): load it into an SDL texture so the
    // ImGui SDL renderer backend can draw it as the header background.
    {
        SDL_RWops *rw = SDL_RWFromConstMem(gt4l_banner, static_cast<int>(gt4l_banner_size));
        SDL_Surface *surf = rw ? SDL_LoadBMP_RW(rw, 1) : nullptr;
        if (surf) {
            g_banner_tex = SDL_CreateTextureFromSurface(renderer, surf);
            SDL_FreeSurface(surf);
        }
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    apply_style();
    load_fonts();
    ImGui_ImplSDL2_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer2_Init(renderer);

    auto app = std::make_unique<App>();
    app->window = window;
    app->init(argc, argv);
    if (app->quit_after_game) app->play();

    // GT4L_SCREENSHOT=<page>:<file.bmp> renders one page and saves it (used to check the look headless).
    int shot_page = -1;
    std::string shot_file;
    if (const char *shot = std::getenv("GT4L_SCREENSHOT")) {
        const char *colon = std::strchr(shot, ':');
        if (colon) {
            shot_page = std::atoi(shot);
            shot_file = colon + 1;
            app->page = std::clamp(shot_page, 0, PageCount - 1);
        }
    }
    const int shot_frames = std::getenv("GT4L_SCREENSHOT_FRAMES") ? std::max(2, std::atoi(std::getenv("GT4L_SCREENSHOT_FRAMES"))) : 6;

    bool done = false;
    int frames = 0;
    while (!done) {
        SDL_Event e;
        const bool idle = SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED;
        if (SDL_WaitEventTimeout(&e, idle ? 250 : 33)) {
            do {
                ImGui_ImplSDL2_ProcessEvent(&e);
                if (e.type == SDL_QUIT) done = true;
                if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_CLOSE && e.window.windowID == SDL_GetWindowID(window))
                    done = true;
                if (e.type == SDL_JOYDEVICEADDED || e.type == SDL_JOYDEVICEREMOVED) app->refresh_devices();
            } while (SDL_PollEvent(&e));
        }
        app->poll_game();
        if (app->upd->snapshot().state == Updater::State::Done) {
            app->save();
            pf::Process p;
            std::string err;
            pf::spawn({pf::exe_path(), "--updated"}, {}, "", app->base, p, err);
            done = true;
        }
        if (idle && frames > 2 && shot_page < 0) continue;

        ImGui_ImplSDLRenderer2_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();
        app->draw();
        ImGui::Render();
        SDL_RenderSetScale(renderer, io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
        SDL_SetRenderDrawColor(renderer, 21, 23, 29, 255);
        SDL_RenderClear(renderer);
        ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData(), renderer);
        ++frames;
        if (shot_page >= 0 && frames == shot_frames) {
            int w = 0, h = 0;
            SDL_GetRendererOutputSize(renderer, &w, &h);
            SDL_Surface *surf = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
            if (surf && SDL_RenderReadPixels(renderer, nullptr, SDL_PIXELFORMAT_ARGB8888, surf->pixels, surf->pitch) == 0)
                SDL_SaveBMP(surf, shot_file.c_str());
            if (surf) SDL_FreeSurface(surf);
            done = true;
        }
        SDL_RenderPresent(renderer);
    }

    app->save();
    if (app->game_running) {
        // Leave the game running; the launcher just closes.
    }
    app.reset();
    ImGui_ImplSDLRenderer2_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
