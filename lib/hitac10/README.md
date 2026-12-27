# HITAC 10 Target Runtime & Linker Library (`lib/hitac10`)

`sgcc --target=hitac10` embeds all standard C99 headers (`<stdio.h>`, `<stdlib.h>`, `<string.h>`, `<stdint.h>`, `<stdbool.h>`, `<stdarg.h>`, `<limits.h>`, `<math.h>`, `<complex.h>`, etc.) and synthesizes Page-0 helpers, startup (`__start`), built-ins (`putchar`, `getchar`, `puts`, `putint`, `exit`, `abort`, `atexit`, `memcpy`, `memset`, `memcmp`, `strlen`, `strcmp`, `strcpy`, `strncpy`), and 16/32/64-bit / IEEE-754 soft-float runtime routines on demand at compile/link time.

## Memory & ABI Summary
- **Address Space**: 32K words (64 KB), byte address = `(word_addr << 1) | byte_lane`, big-endian.
- **Data Model**: `char`=1B (unsigned), `short`/`int`/`ptr`=2B, `long`=4B, `long long`/`double`=8B.
- **CPU Modes**: `--cpu=ext` (default, hardware `M`/`D`/double-shift EC instructions) and `--cpu=basic` (16 base instructions only).
- **ELF32 Object Format (`-c`)**: `e_machine = 0x4810` (`SGCC_ELF_MACHINE_HITAC10`), `e_flags = 0x1` for `--cpu=basic`, relocations `R_H10_WORD16 (1)`, `R_H10_BYTE16 (2)`, `R_H10_AUTO16 (3)`.

## Sample Linker Scripts
- `default_32kw.ld`: Standard 32KW layout (`sgcc --target=hitac10 -T lib/hitac10/default_32kw.ld app.c -o app.bin`).
- `compact_8kw.ld`: Strict 8KW (16 KB) layout check (`sgcc --target=hitac10 -T lib/hitac10/compact_8kw.ld ...`).
