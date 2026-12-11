# Toolchain file: cross-compile Windows x86-64 executables from Linux with the
# llvm-mingw (UCRT) toolchain in ~/tools. Usage:
#   cmake -S . -B build/windows-gt4r -G Ninja \
#         -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64-x86-64-ucrt.cmake ...
# The cmake/mingw-compat directory provides the POSIX header names the sources
# include (<netdb.h>, <sys/socket.h>, ...) on Windows; see win32_compat.hpp.

set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(CMAKE_CROSSCOMPILING TRUE)

set(TOOLCHAIN_HOME "$ENV{HOME}/tools/llvm-mingw-20261020-ucrt-ubuntu-22.04-x86_64"
    CACHE PATH "llvm-mingw toolchain home")
set(TRIPLE x86_64-w64-mingw32)

set(CMAKE_C_COMPILER   "${TOOLCHAIN_HOME}/bin/${TRIPLE}-clang")
set(CMAKE_CXX_COMPILER "${TOOLCHAIN_HOME}/bin/${TRIPLE}-clang++")
set(CMAKE_RC_COMPILER   "${TOOLCHAIN_HOME}/bin/${TRIPLE}-windres")
set(CMAKE_STRIP          "${TOOLCHAIN_HOME}/bin/${TRIPLE}-strip")

set(CMAKE_FIND_ROOT_PATH "${TOOLCHAIN_HOME}/${TRIPLE}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)

# Self-contained executables: the C++ runtime and winpthread are linked in
# statically, so the .exe needs no toolchain DLLs next to it (ws2_32 and the
# UCRT base DLLs are Windows system components).
set(CMAKE_EXE_LINKER_FLAGS_INIT "-static")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "-static")