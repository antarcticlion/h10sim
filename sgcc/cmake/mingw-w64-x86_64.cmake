# CMake toolchain file for cross-compiling Windows x86_64 binaries via MinGW-w64 / MXE
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)

find_program(MINGW_CC  NAMES x86_64-w64-mingw32-gcc x86_64-w64-mingw32.static-gcc REQUIRED)
find_program(MINGW_CXX NAMES x86_64-w64-mingw32-g++ x86_64-w64-mingw32.static-g++ REQUIRED)
find_program(MINGW_RC  NAMES x86_64-w64-mingw32-windres x86_64-w64-mingw32.static-windres)

set(CMAKE_C_COMPILER   ${MINGW_CC})
set(CMAKE_CXX_COMPILER ${MINGW_CXX})
if(MINGW_RC)
    set(CMAKE_RC_COMPILER ${MINGW_RC})
endif()

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
