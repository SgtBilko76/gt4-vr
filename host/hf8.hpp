// Next Level Racing HF8 haptic pad over its USB serial port.
// Protocol (buttplug.io nextlevelracing protocol + device config): 115200 8N1, one command per motor:
//   "M<motor><speed>\r"   motor 0..7, speed 0..255 (0 = off)
// Motors: 0 right thigh, 1 left thigh, 2 right buttock, 3 left buttock,
//         4 right back, 5 left back, 6 right shoulder, 7 left shoulder.
// Used by the launcher (Test button) and by ps2run (game effects).
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace hf8 {

enum Motor : int {
    RightThigh = 0,
    LeftThigh = 1,
    RightSeat = 2,
    LeftSeat = 3,
    RightBack = 4,
    LeftBack = 5,
    RightShoulder = 6,
    LeftShoulder = 7,
    MotorCount = 8,
};

const char *motor_name(int motor);

class Pad {
public:
    Pad() = default;
    ~Pad();
    Pad(const Pad &) = delete;
    Pad &operator=(const Pad &) = delete;

    // port: "COM5" on Windows, "/dev/ttyACM0" on Linux.
    bool open(const std::string &port);
    void close();
    bool is_open() const;
    const std::string &error() const { return error_; }

    // Sends only motors whose value changed (the pad keeps the last speed).
    bool set(int motor, int speed);
    bool set_all(const std::array<std::uint8_t, MotorCount> &speeds);
    bool stop();

private:
    bool write(const std::string &command);
#ifdef _WIN32
    void *handle_ = nullptr;
#else
    int fd_ = -1;
#endif
    std::array<int, MotorCount> last_{-1, -1, -1, -1, -1, -1, -1, -1};
    std::string error_;
};

// Serial ports that could be the pad ("COM3", "/dev/ttyACM0", ...).
std::vector<std::string> list_ports();

}  // namespace hf8
