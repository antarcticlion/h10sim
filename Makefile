CC      ?= gcc
CFLAGS  ?= -std=c11 -Wall -Wextra -O2 -Iinclude -DHITAC10_HOST_CLI=1
SDL_CFG ?= sdl2-config

SDL_CFLAGS := $(shell pkg-config --cflags sdl2 2>/dev/null || $(SDL_CFG) --cflags 2>/dev/null)
SDL_LIBS   := $(shell pkg-config --libs sdl2 2>/dev/null || $(SDL_CFG) --libs 2>/dev/null)
WIN_SIM_LIBS := $(if $(findstring mingw,$(CC)),-lcomdlg32,)

BUILD_DIR ?= build-make

CORE_SRCS := src/h10_hal.c src/h10_cpu.c src/h10_tty.c src/h10_bin.c src/h10_disasm.c
SIM_SRCS  := src/h10_hal.c src/h10_cpu.c src/h10_bin.c src/h10_disasm.c src/h10_console.c src/h10_panel.c

.PHONY: all host sim test clean

all: host sim

host: $(BUILD_DIR)/h10run $(BUILD_DIR)/h10asm $(BUILD_DIR)/h10dis

sim: $(BUILD_DIR)/h10sim

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(BUILD_DIR)/h10run: src/h10run_main.c $(CORE_SRCS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) src/h10run_main.c $(CORE_SRCS) -o $@

$(BUILD_DIR)/h10asm: src/h10asm_main.c src/h10_hal.c src/h10_bin.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) src/h10asm_main.c src/h10_hal.c src/h10_bin.c -o $@

$(BUILD_DIR)/h10dis: src/h10dis_main.c src/h10_hal.c src/h10_bin.c src/h10_disasm.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) src/h10dis_main.c src/h10_hal.c src/h10_bin.c src/h10_disasm.c -o $@

$(BUILD_DIR)/h10sim: src/h10sim_main.c $(SIM_SRCS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(SDL_CFLAGS) src/h10sim_main.c $(SIM_SRCS) $(SDL_LIBS) $(WIN_SIM_LIBS) -o $@

$(BUILD_DIR)/test_hitac10: tests/test_hitac10.c $(CORE_SRCS) src/h10_console.c src/h10_panel.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) tests/test_hitac10.c $(CORE_SRCS) src/h10_console.c src/h10_panel.c -o $@

test: $(BUILD_DIR)/test_hitac10
	./$(BUILD_DIR)/test_hitac10

clean:
	rm -rf $(BUILD_DIR)
