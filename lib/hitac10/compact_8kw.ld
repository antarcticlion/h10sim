/* compact_8kw.ld — HITAC 10 8K-word (16 KB) memory budget linker script for sgcc */
MEMORY {
    ZP   (rwx) : ORIGIN = 0x0000, LENGTH = 0x0400  /* Page 0: word 0x0000..0x01FF (zero-page helpers) */
    BOOT (rwx) : ORIGIN = 0x0400, LENGTH = 0x0400  /* Page 1: word 0x0200..0x03FF (__start & runtime) */
    RAM  (rwx) : ORIGIN = 0x0800, LENGTH = 0x3800  /* Pages 2..15: word 0x0400..0x1FFF (8K-word cap)  */
}
SECTIONS {
    .text   0x0800 : { *(.text .text.*) } > RAM
    .rodata        : { *(.rodata .rodata.*) } > RAM
    .data          : { *(.data .data.*) } > RAM
    .bss           : { __bss_start = .; *(.bss .bss.*) *(COMMON) __bss_end = .; } > RAM
}
