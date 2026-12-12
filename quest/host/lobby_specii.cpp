// SPDX-License-Identifier: GPL-3.0-or-later
//
// The Spec II app's Online Lobby (owner 2026-12-12: "i miss the Online Lobby function from our GT4
// Online version"). GT4 Online (retail v2.00) has the full lobby stack (gt4_results.cpp: race
// conductor probes + status heartbeats); the Spec II app builds with GT4VR_ONLINE=OFF and its stubs
// (online_off.cpp), so its VR menu had no Lobby page. This is the lightweight equivalent for Spec II:
//
//   - A race room is its own relay group (ps2::net::set_group): only players of the same room meet
//     in Multi-LAN Race - exactly how GT4 Online's rooms work.
//   - While in a room, a status heartbeat every 10 s lists it on the gt4-results server
//     (POST /api/report, type=status), so the Lobby page (online_panel.cpp, fetching /api/rooms)
//     shows it - create / join / leave work like in GT4 Online.
//   - No race-conductor probes: Spec II's addresses differ from retail's, and the room listing only
//     needs the heartbeats (the track / car / lap columns stay "-" for Spec II rooms).
//
// Off unless config.txt sets PS2_RESULTS_SERVER (quest_main.cpp defaults it on for the Spec II
// build; "off" or unset = no Lobby page, the old behaviour). PS2_NET_NAME gives the device id.
#include "gt4_results.h"

#include "online_panel.h"
#include "ps2/net.hpp"

#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <thread>

namespace gt4::results {

// The gt4::results::notePing/pingMs the online panel links against (the Spec II build has no
// gt4_results.cpp): ping to the results server (the relay's host) in ms, median of the last 5.
namespace {
std::mutex g_ping_mutex;
std::deque<int> g_ping_samples;
}  // namespace

void notePing(int ms)
{
    if (ms < 0 || ms > 9999)
        return;
    std::lock_guard<std::mutex> lock(g_ping_mutex);
    g_ping_samples.push_back(ms);
    while (g_ping_samples.size() > 5)
        g_ping_samples.pop_front();
}

int pingMs()
{
    std::lock_guard<std::mutex> lock(g_ping_mutex);
    if (g_ping_samples.empty())
        return -1;
    std::deque<int> s = g_ping_samples;
    std::sort(s.begin(), s.end());
    return s[s.size() / 2];
}

namespace lobby_specii {
namespace {

std::atomic<bool> g_active{false};
std::string g_host, g_port = "27314", g_device;
std::mutex g_room_mutex;
Room g_room;
std::atomic<long long> g_last_status{-1000000};

std::string json_str(const std::string &s)
{
    std::string o = "\"";
    for (unsigned char c : s)
    {
        if (c == '"' || c == '\\')
        {
            o += '\\';
            o += static_cast<char>(c);
        }
        else if (c < 0x20)
        {
            char b[8];
            std::snprintf(b, sizeof b, "\\u%04x", c);
            o += b;
        }
        else
            o += static_cast<char>(c);
    }
    return o + "\"";
}

// One POST /api/report; returns the HTTP status (0 = no connection). Same wire format as the retail
// stack's post(), so the results server sees Spec II rooms like any other.
int post(const std::string &body)
{
    addrinfo hints{}, *res = nullptr;
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(g_host.c_str(), g_port.c_str(), &hints, &res) != 0 || !res)
        return 0;
    int status = 0;
    for (const addrinfo *a = res; a && !status; a = a->ai_next)
    {
        const int fd = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
        if (fd < 0)
            continue;
        timeval tv{5, 0};
        setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
        const auto t0 = std::chrono::steady_clock::now();
        if (connect(fd, a->ai_addr, a->ai_addrlen) == 0)
        {
            gt4::results::notePing(static_cast<int>(
                std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count()));
            const std::string req = "POST /api/report HTTP/1.1\r\nHost: " + g_host +
                                    "\r\nContent-Type: application/json\r\nContent-Length: " +
                                    std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n" + body;
            if (send(fd, req.data(), static_cast<ssize_t>(req.size()), MSG_NOSIGNAL) == static_cast<ssize_t>(req.size()))
            {
                char buf[64] = {};
                const ssize_t got = recv(fd, buf, sizeof buf - 1, 0);
                if (got > 12 && std::strncmp(buf, "HTTP/1.", 7) == 0)
                    status = std::atoi(buf + 9);
            }
        }
        close(fd);
    }
    freeaddrinfo(res);
    return status;
}

void set_room(Room room)
{
    {
        std::lock_guard<std::mutex> lock(g_room_mutex);
        g_room = room;
    }
    ps2::net::set_group(room.id);
    g_last_status.store(-1000000);  // report the change right away
    std::fprintf(stderr, "[lobby] Spec II room %s%s\n", room.id.empty() ? "(none)" : room.id.c_str(),
                 room.host ? " (host)" : "");
}

void heartbeat()
{
    for (;;)
    {
        std::this_thread::sleep_for(std::chrono::seconds(2));
        std::lock_guard<std::mutex> lock(g_room_mutex);
        if (g_room.id.empty())
            continue;
        const long long now = static_cast<long long>(std::chrono::duration_cast<std::chrono::seconds>(
                                                      std::chrono::system_clock::now().time_since_epoch())
                                                      .count());
        if (now - g_last_status.load() < 10)
            continue;
        g_last_status.store(now);
        std::string body = std::string("{\"v\":1,\"type\":\"status\",\"state\":\"lobby\",\"product\":\"SPEC2V110\",") +
                           "\"device\":" + json_str(g_device) + ",\"player\":" + json_str(g_device) +
                           ",\"room\":" + json_str(g_room.id) + ",\"host\":" + (g_room.host ? "true" : "false") + "}";
        post(body);
    }
}

}  // namespace

void install()
{
    if (g_active.exchange(true))
        return;
    const char *sv = std::getenv("PS2_RESULTS_SERVER");
    if (!sv || !sv[0] || std::strcmp(sv, "off") == 0)
    {
        g_active.store(false);
        return;
    }
    g_host = sv;
    if (const auto colon = g_host.rfind(':'); colon != std::string::npos)
    {
        g_port = g_host.substr(colon + 1);
        g_host.resize(colon);
    }
    if (const char *nm = std::getenv("PS2_NET_NAME"); nm && nm[0])
        g_device = nm;
    else
        g_device = "Quest";
    std::thread(heartbeat).detach();
    std::fprintf(stderr, "[lobby] Spec II lobby on: rooms of %s:%s listed as %s\n", g_host.c_str(), g_port.c_str(),
                 g_device.c_str());
}

bool active() { return g_active.load(); }

}  // namespace lobby_specii

// The Spec II app's room functions (online_off.cpp provides the GT4 Online stubs; this file is
// compiled into the Spec II build instead - see CMakeLists.txt GT4VR_LOBBY).
Room room()
{
    std::lock_guard<std::mutex> lock(lobby_specii::g_room_mutex);
    return lobby_specii::g_room;
}

void createRoom() { lobby_specii::set_room({"R" + lobby_specii::g_device, true}); }

void joinRoom(const std::string &id)
{
    if (id.empty())
        return leaveRoom();
    lobby_specii::set_room({id.substr(0, 8), false});
}

void leaveRoom() { lobby_specii::set_room({}); }

}  // namespace gt4::results