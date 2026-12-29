# Cross-compile for 64-bit Windows on Linux, with LLVM-MinGW in .tools/llvm-mingw (see README.md).
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(tools "${CMAKE_CURRENT_LIST_DIR}/../.tools/llvm-mingw")
set(CMAKE_C_COMPILER "${tools}/bin/x86_64-w64-mingw32-clang")
set(CMAKE_CXX_COMPILER "${tools}/bin/x86_64-w64-mingw32-clang++")
set(CMAKE_RC_COMPILER "${tools}/bin/x86_64-w64-mingw32-windres")
set(CMAKE_FIND_ROOT_PATH "${tools}/x86_64-w64-mingw32")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
# The C++ library goes into each program, so nothing has to be installed on Windows.
set(CMAKE_EXE_LINKER_FLAGS_INIT "-static")
