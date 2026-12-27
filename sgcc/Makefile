# Fallback Makefile for standalone sgcc (Linux / MinGW-w64)
CC      ?= gcc
CFLAGS  ?= -std=c11 -O2 -Wall -Wextra -DSGCC_HOST_TEST
LDFLAGS ?= -lm
OUT     ?= sgcc

INCS := -Isrc -Isrc/cray1 -Isrc/disasm -Isrc/include -Isdk/sgx/include
SRCS := \
    src/sgcc_main.c src/sgcc_pp.c src/sgcc_lex.c src/sgcc_type.c \
    src/sgcc_soft.c src/sgcc_parse.c src/sgcc_target.c src/sgcc_link.c \
    src/target_m33.c src/target_x86.c src/target_6502.c src/target_z80.c \
    src/target_68000.c src/target_cray1.c src/target_agc.c src/target_hitac10.c \
    src/cray1/cray1_asm.c src/disasm/fdisasm.c

.PHONY: all clean

all: $(OUT)

$(OUT): $(SRCS)
	$(CC) $(CFLAGS) $(INCS) $(SRCS) $(LDFLAGS) -o $@

clean:
	rm -f $(OUT) sgcc sgcc.exe
