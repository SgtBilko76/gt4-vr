// SPDX-License-Identifier: GPL-3.0-or-later
// Windows stand-in for <sys/socket.h>: winsock2.h + ws2tcpip.h provide the
// socket API; win32_compat.hpp adds close()/fcntl()/poll()/MSG_NOSIGNAL.
#pragma once
#include "win32_compat.hpp"