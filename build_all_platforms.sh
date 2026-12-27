#!/usr/bin/env bash
# build_all_platforms.sh — Build sgcc (HITAC 10 enabled), hitac10-sgx simulator/CLI,
# and HITAC 10 TinyBASIC / algorithm binaries across Linux, Windows (MinGW-w64/MXE), and sgnano SGX.
#
# Usage:
#   ./build_all_platforms.sh                # Auto-detect installed toolchains and build all available targets
#   ./build_all_platforms.sh --linux        # Build Linux x86_64 binaries (sgcc, h10run, h10asm, h10dis, + h10sim if SDL2 present)
#   ./build_all_platforms.sh --windows      # Cross-compile Windows x86_64 .exe via MinGW-w64 / MXE
#   ./build_all_platforms.sh --sgnano       # Cross-compile sgnano .sgx via arm-none-eabi-gcc
#   ./build_all_platforms.sh --hitac10      # Rebuild HITAC 10 .bin images (tinybasic.bin + 6 C programs + mandel16.bin)
#   ./build_all_platforms.sh --linux --hitac10

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SGCC_DIR="$ROOT/sgcc"
H10_DIR="$ROOT"
EX_DIR="$ROOT/examples/hitac10_tinybasic"
SGX_SDK="$ROOT/sgcc/sdk/sgx"

DO_LINUX=0
DO_WINDOWS=0
DO_SGNANO=0
DO_HITAC10=0

if [ $# -eq 0 ]; then
    DO_LINUX=1
    DO_WINDOWS=1
    DO_SGNANO=1
    DO_HITAC10=1
    AUTO_MODE=1
else
    AUTO_MODE=0
    for arg in "$@"; do
        case "$arg" in
            --linux|--linux-only) DO_LINUX=1 ;;
            --windows)            DO_WINDOWS=1 ;;
            --sgnano|--sgx)       DO_SGNANO=1 ;;
            --hitac10)            DO_HITAC10=1 ;;
            --all)                DO_LINUX=1; DO_WINDOWS=1; DO_SGNANO=1; DO_HITAC10=1 ;;
            -h|--help)
                sed -n '2,12p' "$0"
                exit 0 ;;
            *)
                echo "Unknown option: $arg" >&2
                exit 2 ;;
        esac
    done
fi

SGCC_SRCS=(
    "$SGCC_DIR/src/sgcc_main.c"
    "$SGCC_DIR/src/sgcc_pp.c"
    "$SGCC_DIR/src/sgcc_lex.c"
    "$SGCC_DIR/src/sgcc_type.c"
    "$SGCC_DIR/src/sgcc_soft.c"
    "$SGCC_DIR/src/sgcc_parse.c"
    "$SGCC_DIR/src/sgcc_target.c"
    "$SGCC_DIR/src/sgcc_link.c"
    "$SGCC_DIR/src/target_m33.c"
    "$SGCC_DIR/src/target_x86.c"
    "$SGCC_DIR/src/target_6502.c"
    "$SGCC_DIR/src/target_z80.c"
    "$SGCC_DIR/src/target_68000.c"
    "$SGCC_DIR/src/target_cray1.c"
    "$SGCC_DIR/src/target_agc.c"
    "$SGCC_DIR/src/target_hitac10.c"
    "$SGCC_DIR/src/cray1/cray1_asm.c"
    "$SGCC_DIR/src/disasm/fdisasm.c"
)
SGCC_INCS=(
    "-I$SGCC_DIR/src"
    "-I$SGCC_DIR/src/cray1"
    "-I$SGCC_DIR/src/disasm"
    "-I$SGCC_DIR/src/include"
    "-I$SGCC_DIR/sdk/sgx/include"
)

H10_CORE_SRCS=(
    "$H10_DIR/src/h10_hal.c"
    "$H10_DIR/src/h10_cpu.c"
    "$H10_DIR/src/h10_tty.c"
    "$H10_DIR/src/h10_bin.c"
    "$H10_DIR/src/h10_disasm.c"
)
H10_SIM_SRCS=(
    "$H10_DIR/src/h10sim_main.c"
    "$H10_DIR/src/h10_hal.c"
    "$H10_DIR/src/h10_cpu.c"
    "$H10_DIR/src/h10_bin.c"
    "$H10_DIR/src/h10_disasm.c"
    "$H10_DIR/src/h10_console.c"
    "$H10_DIR/src/h10_panel.c"
)

build_linux() {
    echo "=== [Linux x86_64] Building sgcc & h10sim ==="
    local out="$ROOT/bin/linux-x86_64"
    local tmp_obj="$ROOT/.build_linux_obj"
    mkdir -p "$out" "$tmp_obj"

    # Build sgcc in parallel (direct gcc works even without cmake/make)
    local objs=()
    local jobs="${NPROC:-$(nproc 2>/dev/null || echo 4)}"
    for s in "${SGCC_SRCS[@]}"; do
        local o="$tmp_obj/$(basename "$s").o"
        objs+=("$o")
        gcc -std=c11 -O2 -Wall -Wextra -DSGCC_HOST_TEST "${SGCC_INCS[@]}" -c "$s" -o "$o" &
        while [ "$(jobs -rp | wc -l)" -ge "$jobs" ]; do sleep 0.05; done
    done
    wait
    gcc -O2 "${objs[@]}" -lm -o "$out/sgcc"
    rm -rf "$tmp_obj"

    # Build HITAC 10 CLI tools + run unit tests
    local hflags=(-std=c11 -Wall -Wextra -Werror -O2 -DHITAC10_HOST_CLI=1 "-I$H10_DIR/include")
    gcc "${hflags[@]}" "$H10_DIR/src/h10run_main.c" "${H10_CORE_SRCS[@]}" -o "$out/h10run"
    gcc "${hflags[@]}" "$H10_DIR/src/h10asm_main.c" "$H10_DIR/src/h10_hal.c" "$H10_DIR/src/h10_bin.c" -o "$out/h10asm"
    gcc "${hflags[@]}" "$H10_DIR/src/h10dis_main.c" "$H10_DIR/src/h10_hal.c" "$H10_DIR/src/h10_bin.c" "$H10_DIR/src/h10_disasm.c" -o "$out/h10dis"
    gcc "${hflags[@]}" "$H10_DIR/tests/test_hitac10.c" "${H10_CORE_SRCS[@]}" "$H10_DIR/src/h10_console.c" "$H10_DIR/src/h10_panel.c" -o "$out/.test_hitac10"
    "$out/.test_hitac10"
    rm -f "$out/.test_hitac10"

    # Build SDL2 simulator if libsdl2-dev is installed
    if pkg-config --exists sdl2 2>/dev/null; then
        # shellcheck disable=SC2046
        gcc "${hflags[@]}" $(pkg-config --cflags sdl2) "${H10_SIM_SRCS[@]}" $(pkg-config --libs sdl2) -o "$out/h10sim"
        echo "  [OK] Built $out/h10sim (SDL2)"
    else
        echo "  [INFO] libsdl2-dev not found; skipped Linux h10sim (install libsdl2-dev to build h10sim)"
    fi

    if command -v strip >/dev/null 2>&1; then
        strip "$out/sgcc" "$out/h10run" "$out/h10asm" "$out/h10dis" 2>/dev/null || true
        [ -f "$out/h10sim" ] && strip "$out/h10sim" 2>/dev/null || true
    fi
    echo "  [OK] Linux x86_64 binaries ready in $out"
}

build_windows() {
    local mingw_cc=""
    for cand in x86_64-w64-mingw32-gcc x86_64-w64-mingw32.static-gcc; do
        if command -v "$cand" >/dev/null 2>&1; then
            mingw_cc="$cand"
            break
        fi
    done
    if [ -z "$mingw_cc" ]; then
        if [ "$AUTO_MODE" -eq 1 ]; then
            echo "=== [Windows x86_64] Skipped (x86_64-w64-mingw32-gcc not found) ==="
            return 0
        fi
        echo "ERROR: x86_64-w64-mingw32-gcc (MinGW-w64 / MXE) not found in PATH" >&2
        exit 1
    fi

    echo "=== [Windows x86_64] Cross-compiling with $mingw_cc ==="
    local out="$ROOT/bin/windows-x86_64"
    local tmp_obj="$ROOT/.build_win_obj"
    mkdir -p "$out" "$tmp_obj"

    local objs=()
    local jobs="${NPROC:-$(nproc 2>/dev/null || echo 4)}"
    for s in "${SGCC_SRCS[@]}"; do
        local o="$tmp_obj/$(basename "$s").o"
        objs+=("$o")
        "$mingw_cc" -std=c11 -O2 -Wall -Wextra -DSGCC_HOST_TEST "${SGCC_INCS[@]}" -c "$s" -o "$o" &
        while [ "$(jobs -rp | wc -l)" -ge "$jobs" ]; do sleep 0.05; done
    done
    wait
    "$mingw_cc" -O2 -static "${objs[@]}" -lm -o "$out/sgcc.exe"
    rm -rf "$tmp_obj"

    local hflags=(-std=c11 -Wall -Wextra -O2 -DHITAC10_HOST_CLI=1 "-I$H10_DIR/include")
    "$mingw_cc" "${hflags[@]}" -static "$H10_DIR/src/h10run_main.c" "${H10_CORE_SRCS[@]}" -o "$out/h10run.exe"
    "$mingw_cc" "${hflags[@]}" -static "$H10_DIR/src/h10asm_main.c" "$H10_DIR/src/h10_hal.c" "$H10_DIR/src/h10_bin.c" -o "$out/h10asm.exe"
    "$mingw_cc" "${hflags[@]}" -static "$H10_DIR/src/h10dis_main.c" "$H10_DIR/src/h10_hal.c" "$H10_DIR/src/h10_bin.c" "$H10_DIR/src/h10_disasm.c" -o "$out/h10dis.exe"

    local mingw_pkg="${mingw_cc%-gcc}-pkg-config"
    if command -v "$mingw_pkg" >/dev/null 2>&1 && "$mingw_pkg" --exists sdl2 2>/dev/null; then
        # shellcheck disable=SC2046
        "$mingw_cc" "${hflags[@]}" $("$mingw_pkg" --cflags sdl2) "${H10_SIM_SRCS[@]}" $("$mingw_pkg" --libs sdl2) -lcomdlg32 -o "$out/h10sim.exe"
        echo "  [OK] Built $out/h10sim.exe (SDL2)"
    else
        echo "  [INFO] MinGW SDL2 pkg-config not found; skipped Windows h10sim.exe"
    fi
    echo "  [OK] Windows x86_64 binaries ready in $out"
}

build_sgnano() {
    if ! command -v arm-none-eabi-gcc >/dev/null 2>&1 || ! command -v cmake >/dev/null 2>&1; then
        if [ "$AUTO_MODE" -eq 1 ]; then
            echo "=== [sgnano SGX] Skipped (arm-none-eabi-gcc or cmake not found) ==="
            return 0
        fi
        echo "ERROR: arm-none-eabi-gcc and cmake are required to build .sgx binaries" >&2
        exit 1
    fi

    echo "=== [sgnano SGX] Cross-compiling sgcc.sgx & h10{run,asm,dis}.sgx ==="
    local out="$ROOT/bin/sgnano-sgx"
    mkdir -p "$out"

    local gen_flag=()
    command -v ninja >/dev/null 2>&1 && gen_flag=(-G Ninja)

    cmake -S "$SGCC_DIR" -B "$SGCC_DIR/build/sgnano-sgx" "${gen_flag[@]}" \
        -DCMAKE_TOOLCHAIN_FILE="$SGCC_DIR/cmake/arm-none-eabi-sgx.cmake" \
        -DCMAKE_BUILD_TYPE=Release
    cmake --build "$SGCC_DIR/build/sgnano-sgx" -j
    cp -f "$SGCC_DIR/build/sgnano-sgx/sgx/sgcc.sgx" "$out/sgcc.sgx"

    cmake -S "$H10_DIR" -B "$H10_DIR/build-sgx" "${gen_flag[@]}" \
        -DCMAKE_TOOLCHAIN_FILE="$H10_DIR/cmake/toolchain-arm-none-eabi.cmake" \
        -DSGX_SDK_DIR="$SGX_SDK" \
        -DHITAC10_HOST_CLI=OFF -DHITAC10_SDL2_SIM=OFF \
        -DCMAKE_BUILD_TYPE=Release
    cmake --build "$H10_DIR/build-sgx" -j
    cp -f "$H10_DIR/build-sgx/sgx/h10run.sgx" "$out/h10run.sgx"
    cp -f "$H10_DIR/build-sgx/sgx/h10asm.sgx" "$out/h10asm.sgx"
    cp -f "$H10_DIR/build-sgx/sgx/h10dis.sgx" "$out/h10dis.sgx"
    echo "  [OK] sgnano SGX binaries ready in $out"
}

build_hitac10() {
    echo "=== [HITAC 10] Building TinyBASIC (<8K words) & 6 algorithms ==="
    local sgcc_bin="$ROOT/bin/linux-x86_64/sgcc"
    local h10asm_bin="$ROOT/bin/linux-x86_64/h10asm"
    local out="$ROOT/bin/hitac10"
    mkdir -p "$out"
    [ -x "$sgcc_bin" ]   || { echo "ERROR: $sgcc_bin not found (run --linux first)" >&2; exit 1; }
    [ -x "$h10asm_bin" ] || { echo "ERROR: $h10asm_bin not found (run --linux first)" >&2; exit 1; }

    for cpu in ext basic; do
        "$sgcc_bin" --target=hitac10 "--cpu=$cpu" -Os "$EX_DIR/tinybasic.c" -o "$out/tinybasic_${cpu}.bin"
        local bytes
        bytes=$(wc -c < "$out/tinybasic_${cpu}.bin")
        local words=$(( (bytes - 10) / 2 ))
        if [ "$words" -ge 8192 ]; then
            echo "ERROR: tinybasic_${cpu}.bin exceeded 8K words ($words words)" >&2
            exit 1
        fi
        echo "  [SIZE] tinybasic_${cpu}.bin: ${words} words (< 8192 OK)"
    done
    cp -f "$out/tinybasic_ext.bin" "$out/tinybasic.bin"
    cp -f "$out/tinybasic_ext.bin" "$H10_DIR/samples/tinybasic.bin"

    for name in shell merge heap quick hanoi mandel; do
        for cpu in ext basic; do
            "$sgcc_bin" --target=hitac10 "--cpu=$cpu" -Os "$EX_DIR/c/${name}.c" -o "$out/${name}_${cpu}.bin"
        done
    done
    "$h10asm_bin" "$H10_DIR/samples/mandel16.asm" -o "$out/mandel16.bin"
    cp -f "$out/mandel16.bin" "$H10_DIR/samples/mandel16.bin"
    echo "  [OK] HITAC 10 binaries ready in $out (and synced to samples/)"
}

[ "$DO_LINUX" -eq 1 ]   && build_linux
[ "$DO_WINDOWS" -eq 1 ] && build_windows
[ "$DO_SGNANO" -eq 1 ]  && build_sgnano
[ "$DO_HITAC10" -eq 1 ] && build_hitac10
echo "=== Done! ==="
