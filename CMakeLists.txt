cmake_minimum_required(VERSION 3.20)
project(hitac10_sgx C ASM)

option(HITAC10_HOST_CLI "Build native host CLI binaries (h10run/h10asm/h10dis)" OFF)
option(HITAC10_SDL2_SIM "Build SDL2 host simulator with 640x480 panel + serial console (h10sim)" OFF)

set(H10_COMMON_SRCS
    src/h10_hal.c
    src/h10_cpu.c
    src/h10_tty.c
    src/h10_bin.c
    src/h10_disasm.c
)

if(HITAC10_HOST_CLI OR HITAC10_SDL2_SIM)
    set(CMAKE_C_STANDARD 11)
    add_compile_options(-Wall -Wextra -O2)
    include_directories(include)

    if(HITAC10_HOST_CLI)
        add_executable(h10run src/h10run_main.c ${H10_COMMON_SRCS})
        target_compile_definitions(h10run PRIVATE HITAC10_HOST_CLI=1)

        add_executable(h10asm src/h10asm_main.c src/h10_hal.c src/h10_bin.c)
        target_compile_definitions(h10asm PRIVATE HITAC10_HOST_CLI=1)

        add_executable(h10dis src/h10dis_main.c src/h10_hal.c src/h10_bin.c src/h10_disasm.c)
        target_compile_definitions(h10dis PRIVATE HITAC10_HOST_CLI=1)

        enable_testing()
        add_executable(test_hitac10 tests/test_hitac10.c
            src/h10_hal.c src/h10_cpu.c src/h10_tty.c
            src/h10_bin.c src/h10_disasm.c src/h10_console.c src/h10_panel.c)
        target_compile_definitions(test_hitac10 PRIVATE HITAC10_HOST_CLI=1)
        add_test(NAME hitac10_unit_tests COMMAND test_hitac10)
    endif()

    if(HITAC10_SDL2_SIM)
        find_package(SDL2 QUIET)
        if(NOT SDL2_FOUND)
            find_package(PkgConfig REQUIRED)
            pkg_check_modules(SDL2 REQUIRED sdl2)
        endif()

        add_executable(h10sim
            src/h10sim_main.c
            src/h10_hal.c
            src/h10_cpu.c
            src/h10_bin.c
            src/h10_disasm.c
            src/h10_console.c
            src/h10_panel.c
        )
        target_compile_definitions(h10sim PRIVATE HITAC10_HOST_CLI=1)
        if(TARGET SDL2::SDL2)
            target_link_libraries(h10sim PRIVATE SDL2::SDL2)
        else()
            target_include_directories(h10sim PRIVATE ${SDL2_INCLUDE_DIRS})
            target_link_libraries(h10sim PRIVATE ${SDL2_LIBRARIES})
        endif()
        if(WIN32)
            target_link_libraries(h10sim PRIVATE comdlg32)
        endif()
    endif()
else()
    # sgnano SDK path (override with -DSGX_SDK_DIR=/path/to/sgnano/sdk/sgx)
    set(SGX_SDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/sdk/sgx" CACHE PATH "Path to sdk/sgx")
    include("${SGX_SDK_DIR}/sgx.cmake")

    # FLAGS 4 = SGX_F_WAIT_KEY (pause only when launched from filer; immediate exit in sgsh)
    sgx_add_program(h10run
        NAME "HITAC10 Emulator (32KW)"
        FLAGS 4
        STACK 16384
        INCLUDES include
        OPTIONS -Wall -Wextra
        SOURCES src/h10run_main.c ${H10_COMMON_SRCS}
    )

    sgx_add_program(h10asm
        NAME "HITAC10 Assembler (32KW)"
        FLAGS 4
        STACK 16384
        INCLUDES include
        OPTIONS -Wall -Wextra
        SOURCES src/h10asm_main.c src/h10_hal.c src/h10_bin.c
    )

    sgx_add_program(h10dis
        NAME "HITAC10 Disassembler (32KW)"
        FLAGS 4
        STACK 16384
        INCLUDES include
        OPTIONS -Wall -Wextra
        SOURCES src/h10dis_main.c src/h10_hal.c src/h10_bin.c src/h10_disasm.c
    )
endif()
