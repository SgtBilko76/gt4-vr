// SPDX-License-Identifier: GPL-3.0-or-later
// POSIX -> winsock compatibility for the Windows cross build (llvm-mingw, UCRT).
//
// The portable sources include the POSIX header names (<netdb.h>, <sys/socket.h>,
// <poll.h>, <sys/syscall.h>, ...) and call a handful of POSIX functions. This
// directory provides those header names on Windows only (it is added to the
// include path when CMAKE_SYSTEM_NAME is Windows); Linux/Android builds never
// see it. winsock2.h already supplies the constants the code uses
// (POLLIN/POLLOUT, TCP_NODELAY, socklen_t, WSAPoll); the shims below cover the
// rest: close(), fcntl(O_NONBLOCK), poll(), syscall(SYS_futex), getrusage(),
// dlopen()/dlsym() and WSAStartup().
#pragma once
#ifdef _WIN32

#include <winsock2.h>
#include <ws2tcpip.h>
// windows.h for GetProcessTimes/LoadLibrary/Sleep. WIN32_LEAN_AND_MEAN keeps
// winsock 1.1 (winsock.h) out so it can never clash with winsock2.h above;
// NOMINMAX keeps the min/max macros away from std::min/std::max. This header
// is force-included into every Windows translation unit (-include), which also
// gives the ~20 files that call std::getenv() without <cstdlib> the declaration.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cerrno>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

// ---------------------------------------------------------------------------
// WSAStartup once per process. Every translation unit that includes a compat
// header gets this; WSAStartup is ref-counted and idempotent, so calling it
// repeatedly is harmless.
namespace {
struct wsa_startup_guard {
    wsa_startup_guard() {
        WSADATA data;
        WSAStartup(MAKEWORD(2, 2), &data);
    }
} __attribute__((unused)) g_wsa_startup_guard;
}  // namespace

// ---------------------------------------------------------------------------
// Constants the POSIX network code uses that winsock does not define.
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0  // Windows has no SIGPIPE; send() ignores unknown flags we pass.
#endif
#ifndef F_GETFL
#define F_GETFL 3
#define F_SETFL 4
#endif
#ifndef O_NONBLOCK
#define O_NONBLOCK 04000
#endif
// POLLIN/POLLOUT/POLLERR/POLLHUP come from winsock2.h (their values differ
// from POSIX, but the code only uses them symbolically and WSAPoll understands
// its own constants).

// ---------------------------------------------------------------------------
// close(): these translation units only close sockets with it (files use the
// stdio/ofstream APIs), so map it to closesocket(). mingw's io.h declares its
// own deprecated close() with C language linkage; matching that keeps the two
// declarations from conflicting.
extern "C" inline int close(int fd) { return closesocket((SOCKET)fd); }

// ---------------------------------------------------------------------------
// fcntl(): only the O_NONBLOCK dance link.cpp's dial() does. F_GETFL reports a
// blocking socket (0); F_SETFL toggles non-blocking via ioctlsocket(FIONBIO).
inline int fcntl(int fd, int cmd, long arg) {
    if (cmd == F_GETFL) return 0;
    if (cmd == F_SETFL) {
        unsigned long mode = (arg & O_NONBLOCK) ? 1UL : 0UL;
        return ioctlsocket((SOCKET)fd, FIONBIO, &mode) == 0 ? 0 : -1;
    }
    errno = EINVAL;
    return -1;
}

// ---------------------------------------------------------------------------
// setsockopt()/getsockopt(): POSIX passes pointers to the option value;
// winsock2.h declares const char*/char* parameters, which refuse an int or a
// struct timeval without a cast. Provide POSIX-shaped overloads. Winsock also
// wants SO_RCVTIMEO/SO_SNDTIMEO as a DWORD of milliseconds instead of a
// struct timeval, so convert here rather than at every call site.
inline int setsockopt(int s, int level, int optname, const void* optval, int optlen) {
    if ((optname == SO_RCVTIMEO || optname == SO_SNDTIMEO) && optlen == (int)sizeof(struct timeval)) {
        struct timeval tv;
        std::memcpy(&tv, optval, sizeof tv);
        const DWORD ms = (DWORD)(tv.tv_sec * 1000 + tv.tv_usec / 1000);
        return setsockopt((SOCKET)s, level, optname, (const char*)&ms, (int)sizeof ms);
    }
    return setsockopt((SOCKET)s, level, optname, (const char*)optval, optlen);
}

inline int getsockopt(int s, int level, int optname, void* optval, int* optlen) {
    return getsockopt((SOCKET)s, level, optname, (char*)optval, optlen);
}

// ---------------------------------------------------------------------------
// poll(): winsock2.h already defines a pollfd struct (with a SOCKET fd member)
// but no poll() function; forward the POSIX shape to WSAPoll.
inline int poll(pollfd* set, unsigned long nfds, int timeout_ms) {
    return WSAPoll(set, nfds, timeout_ms);
}

// ---------------------------------------------------------------------------
// syscall(SYS_futex, ...) — queue.cpp uses Linux futexes for its GS queue.
// Windows has no futex; FUTEX_WAIT is emulated by polling the word (the wake
// call becomes a no-op because waiters observe the value change themselves).
// This costs one spinning core while a frame is queued; correct, if not elegant.
#define SYS_futex 202  // value is irrelevant: only used symbolically via our shim
#define FUTEX_WAIT_PRIVATE 128
#define FUTEX_WAKE_PRIVATE 129

inline long syscall(long num, ...) {
    if (num == SYS_futex) {
        va_list ap;
        va_start(ap, num);
        uint32_t* addr = va_arg(ap, uint32_t*);
        long op = va_arg(ap, long);
        uint32_t val = va_arg(ap, long);
        const struct timespec* ts = va_arg(ap, const struct timespec*);
        va_end(ap);
        if (op == FUTEX_WAKE_PRIVATE) return 0;  // waiters poll the word
        if (op != FUTEX_WAIT_PRIVATE) { errno = EINVAL; return -1; }
        // FUTEX_WAIT_PRIVATE: block while *addr == val, optionally with a timeout.
        ULONGLONG deadline = 0;
        if (ts) {
            ULONGLONG ms = (ULONGLONG)ts->tv_sec * 1000 + ts->tv_nsec / 1000000;
            deadline = GetTickCount64() + ms;
        }
        for (;;) {
            if (*addr != val) return 0;
            if (ts && GetTickCount64() >= deadline) { errno = ETIMEDOUT; return -1; }
            Sleep(0);  // yield the remainder of the timeslice
        }
    }
    errno = ENOSYS;
    return -1;
}

// ---------------------------------------------------------------------------
// getrusage(): window.cpp's title-bar CPU figure. GetProcessTimes gives the
// same two numbers (user/kernel time) in 100 ns units.
struct rusage {
    struct timeval ru_utime;
    struct timeval ru_stime;
};
#define RUSAGE_SELF 0

inline int getrusage(int, struct rusage* out) {
    FILETIME creation, exit, kernel, user;
    if (!GetProcessTimes(GetCurrentProcess(), &creation, &exit, &kernel, &user)) return -1;
    auto to_timeval = [](const FILETIME& ft) {
        ULONGLONG v = (ULONGLONG)ft.dwHighDateTime << 32 | ft.dwLowDateTime;
        struct timeval tv;
        tv.tv_sec = (long)(v / 10000000);
        tv.tv_usec = (long)(v % 10000000) * 10;
        return tv;
    };
    out->ru_utime = to_timeval(user);
    out->ru_stime = to_timeval(kernel);
    return 0;
}

// ---------------------------------------------------------------------------
// dlopen()/dlsym()/dlclose()/dlerror(): pcsx2_bridge.cpp loads the GS bridge
// dynamically. On Windows that means LoadLibrary; the bridge simply fails to
// load when its DLL is absent, which the caller already treats as "no bridge".
#define RTLD_LAZY 1
#define RTLD_NOW 2
#define RTLD_LOCAL 4
#define RTLD_GLOBAL 8

inline void* dlopen(const char* path, int) { return (void*)LoadLibraryA(path); }
inline void* dlsym(void* handle, const char* name) {
    return (void*)GetProcAddress((HMODULE)handle, name);
}
inline int dlclose(void* handle) { return FreeLibrary((HMODULE)handle) ? 0 : -1; }
inline const char* dlerror() {
    static thread_local char buf[256];
    DWORD err = GetLastError();
    snprintf(buf, sizeof buf, "GetLastError = %lu", (unsigned long)err);
    return buf;
}

// ---------------------------------------------------------------------------
// GNU/POSIX extras the portable code uses: memmem (gt4_lan.cpp) and
// localtime_r (online_panel.cpp; Windows has localtime_s with swapped args).
inline void* memmem(const void* haystack, size_t haystack_len, const void* needle, size_t needle_len) {
    if (needle_len == 0) return const_cast<void*>(haystack);
    if (needle_len > haystack_len) return nullptr;
    const unsigned char* h = static_cast<const unsigned char*>(haystack);
    const unsigned char* n = static_cast<const unsigned char*>(needle);
    for (size_t i = 0; i + needle_len <= haystack_len; ++i)
        if (std::memcmp(h + i, n, needle_len) == 0) return const_cast<unsigned char*>(h + i);
    return nullptr;
}

inline struct tm* localtime_r(const time_t* timer, struct tm* out) {
    return localtime_s(out, timer) == 0 ? out : nullptr;
}

// ---------------------------------------------------------------------------
// sysconf() / _SC_PAGESIZE (host/window.cpp reads the page size for the
// resident-memory log line). Mingw has no sysconf at all.
#ifndef _SC_PAGESIZE
#define _SC_PAGESIZE 9999
#endif
#ifndef _SC_NPROCESSORS_ONLN
#define _SC_NPROCESSORS_ONLN 9998
#endif
inline long sysconf(int name) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    switch (name) {
    case _SC_PAGESIZE: return static_cast<long>(si.dwPageSize);
    case _SC_NPROCESSORS_ONLN: return static_cast<long>(si.dwNumberOfProcessors);
    default: return -1;
    }
}

#endif  // _WIN32