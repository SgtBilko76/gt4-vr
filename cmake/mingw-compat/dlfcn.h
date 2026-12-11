// SPDX-License-Identifier: GPL-3.0-or-later
// Windows stand-in for <dlfcn.h>: dlopen()/dlsym() map to LoadLibrary()/
// GetProcAddress() (see win32_compat.hpp).
#pragma once
#include "win32_compat.hpp"