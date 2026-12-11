#include "hf8.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <cerrno>
#include <dirent.h>
#include <fcntl.h>
#include <termios.h>
#include <unistd.h>
#endif

namespace hf8 {

const char *motor_name(int motor) {
    static const char *names[MotorCount] = {"Right thigh", "Left thigh", "Right seat", "Left seat",
                                            "Right back",  "Left back",  "Right shoulder", "Left shoulder"};
    return motor >= 0 && motor < MotorCount ? names[motor] : "?";
}

Pad::~Pad() { close(); }

#ifdef _WIN32

bool Pad::open(const std::string &port) {
    close();
    // \\.\COMnn works for every port number (COM10+ need it).
    const std::string path = port.rfind("\\\\.\\", 0) == 0 ? port : "\\\\.\\" + port;
    HANDLE h = CreateFileA(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        error_ = "cannot open " + port + " (error " + std::to_string(GetLastError()) + ")";
        return false;
    }
    DCB dcb{};
    dcb.DCBlength = sizeof dcb;
    GetCommState(h, &dcb);
    dcb.BaudRate = 115200;
    dcb.ByteSize = 8;
    dcb.Parity = NOPARITY;
    dcb.StopBits = ONESTOPBIT;
    dcb.fBinary = TRUE;
    dcb.fDtrControl = DTR_CONTROL_ENABLE;
    dcb.fRtsControl = RTS_CONTROL_ENABLE;
    dcb.fOutxCtsFlow = FALSE;
    dcb.fOutxDsrFlow = FALSE;
    if (!SetCommState(h, &dcb)) {
        error_ = "cannot configure " + port;
        CloseHandle(h);
        return false;
    }
    COMMTIMEOUTS t{};
    t.WriteTotalTimeoutConstant = 50;
    t.ReadIntervalTimeout = MAXDWORD;
    SetCommTimeouts(h, &t);
    handle_ = h;
    last_.fill(-1);
    error_.clear();
    return true;
}

void Pad::close() {
    if (!handle_) return;
    stop();
    CloseHandle(static_cast<HANDLE>(handle_));
    handle_ = nullptr;
}

bool Pad::is_open() const { return handle_ != nullptr; }

bool Pad::write(const std::string &command) {
    if (!handle_) return false;
    DWORD written = 0;
    if (!WriteFile(static_cast<HANDLE>(handle_), command.data(), static_cast<DWORD>(command.size()), &written, nullptr) ||
        written != command.size()) {
        error_ = "write failed (error " + std::to_string(GetLastError()) + ")";
        return false;
    }
    return true;
}

std::vector<std::string> list_ports() {
    std::vector<std::string> ports;
    char target[512];
    for (int i = 1; i <= 255; ++i) {
        const std::string name = "COM" + std::to_string(i);
        if (QueryDosDeviceA(name.c_str(), target, sizeof target)) ports.push_back(name);
    }
    return ports;
}

#else

bool Pad::open(const std::string &port) {
    close();
    const int fd = ::open(port.c_str(), O_RDWR | O_NOCTTY | O_CLOEXEC);
    if (fd < 0) {
        error_ = "cannot open " + port + ": " + std::strerror(errno) +
                 (errno == EACCES ? " (add your user to the 'dialout' group)" : "");
        return false;
    }
    termios tio{};
    tcgetattr(fd, &tio);
    cfmakeraw(&tio);
    cfsetispeed(&tio, B115200);
    cfsetospeed(&tio, B115200);
    tio.c_cflag |= CLOCAL | CREAD;
    tio.c_cflag &= ~(PARENB | CSTOPB | CSIZE | CRTSCTS);
    tio.c_cflag |= CS8;
    tio.c_cc[VMIN] = 0;
    tio.c_cc[VTIME] = 1;
    if (tcsetattr(fd, TCSANOW, &tio) != 0) {
        error_ = "cannot configure " + port;
        ::close(fd);
        return false;
    }
    fd_ = fd;
    last_.fill(-1);
    error_.clear();
    return true;
}

void Pad::close() {
    if (fd_ < 0) return;
    stop();
    ::close(fd_);
    fd_ = -1;
}

bool Pad::is_open() const { return fd_ >= 0; }

bool Pad::write(const std::string &command) {
    if (fd_ < 0) return false;
    const ssize_t n = ::write(fd_, command.data(), command.size());
    if (n != static_cast<ssize_t>(command.size())) {
        error_ = std::string("write failed: ") + std::strerror(errno);
        return false;
    }
    return true;
}

std::vector<std::string> list_ports() {
    std::vector<std::string> ports;
    if (DIR *d = opendir("/dev")) {
        while (dirent *e = readdir(d)) {
            const std::string n = e->d_name;
            if (n.rfind("ttyACM", 0) == 0 || n.rfind("ttyUSB", 0) == 0) ports.push_back("/dev/" + n);
        }
        closedir(d);
    }
    std::sort(ports.begin(), ports.end());
    return ports;
}

#endif

bool Pad::set(int motor, int speed) {
    if (motor < 0 || motor >= MotorCount) return false;
    speed = std::clamp(speed, 0, 255);
    if (last_[motor] == speed) return true;
    char cmd[16];
    std::snprintf(cmd, sizeof cmd, "M%d%d\r", motor, speed);
    if (!write(cmd)) return false;
    last_[motor] = speed;
    return true;
}

bool Pad::set_all(const std::array<std::uint8_t, MotorCount> &speeds) {
    bool ok = true;
    for (int m = 0; m < MotorCount; ++m) ok = set(m, speeds[m]) && ok;
    return ok;
}

bool Pad::stop() {
    bool ok = true;
    for (int m = 0; m < MotorCount; ++m) {
        last_[m] = -1;  // force the write
        ok = set(m, 0) && ok;
    }
    return ok;
}

}  // namespace hf8
