// SPDX-License-Identifier: GPL-3.0-or-later
// Windows stand-in for <sys/syscall.h>: provides the syscall()/SYS_futex
// shim (emulated with a polling wait) used by the GS queue.
#pragma once
#include "win32_compat.hpp"