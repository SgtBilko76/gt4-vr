// SPDX-License-Identifier: GPL-3.0-or-later
// Windows stand-in for <poll.h>: POLLIN/POLLOUT come from winsock2.h, pollfd
// and poll() are aliased in win32_compat.hpp.
#pragma once
#include "win32_compat.hpp"