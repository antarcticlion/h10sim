#ifndef HITAC10_H
#define HITAC10_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* HITAC 10 Main Memory: 4KW..32KW in 4KW core modules (8 KB..64 KB, 15-bit word addr) */
#define H10_MEM_MIN_KW     4u
#define H10_MEM_MAX_KW     32u
#define H10_MEM_STEP_KW    4u
#define H10_MEM_VARIANTS   8u    /* 4, 8, 12, 16, 20, 24, 28, 32 K-words */
#define H10_MEM_WORDS      32768u
#define H10_MEM_BYTES      65536u
#define H10_MEM_MASK       0x7FFFu
#define H10_PAGE_SIZE      512u
#define H10_PAGE_COUNT     64u
#define H10_PAGE_MASK      0x7E00u
#define H10_OFF_MASK       0x01FFu
#define H10_MAX_INDIRECT   16

/* 5-bit opcodes (bits 15..11) */
#define H10_OP_L           0x01u
#define H10_OP_A           0x02u
#define H10_OP_S           0x03u
#define H10_OP_N           0x04u
#define H10_OP_X           0x05u
#define H10_OP_O           0x06u
#define H10_OP_ST          0x07u
#define H10_OP_B           0x08u
#define H10_OP_BAL         0x09u
#define H10_OP_KCT         0x0Au
#define H10_OP_SE          0x0Cu /* Extended: EA -> EC */
#define H10_OP_CTRL        0x0Du /* Control & skip instructions */
#define H10_OP_IO          0x0Eu /* I/O instructions (0x70xx) */
#define H10_OP_SRL         0x10u
#define H10_OP_SLL         0x11u
#define H10_OP_SRA         0x12u
#define H10_OP_SLA         0x13u
#define H10_OP_SRDL        0x14u /* Extended */
#define H10_OP_SLDL        0x15u /* Extended */
#define H10_OP_SRDA        0x16u /* Extended */
#define H10_OP_SLDA        0x17u /* Extended */
#define H10_OP_LE          0x18u /* Extended */
#define H10_OP_LD          0x19u /* Extended */
#define H10_OP_AD          0x1Au /* Extended */
#define H10_OP_SD          0x1Bu /* Extended */
#define H10_OP_M           0x1Cu /* Extended */
#define H10_OP_D           0x1Du /* Extended */
#define H10_OP_STE         0x1Eu /* Extended */
#define H10_OP_STD         0x1Fu /* Extended */

/* Error flag bits (matching KPE/KME/KAE/KOE) */
#define H10_ERR_OE         0x01u
#define H10_ERR_AE         0x02u
#define H10_ERR_ME         0x04u
#define H10_ERR_PE         0x08u

#define H10X_HEADER_SIZE   10u
#define H10_TTY_RX_EMPTY   (-1)
#define H10_TTY_RX_EOF     (-2)

typedef enum {
    H10_STEP_OK = 0,
    H10_STEP_HALT,
    H10_STEP_OPCODE_ERR,
    H10_STEP_ADDR_ERR,
    H10_STEP_STOPPED,
    H10_STEP_TTY_EOF
} h10_step_result_t;

typedef struct {
    int  (*rx_poll)(void *ctx);
    void (*tx_byte)(void *ctx, uint8_t b);
    void *ctx;
} h10_tty_port_t;

typedef struct {
    uint16_t last_pc;
    uint16_t ir;
    uint16_t mar;
    uint16_t mdr;
    bool     last_mem_write;
    bool     last_skipped;
    bool     running;

    uint32_t sample_count;
    uint32_t acc_pc[15];
    uint32_t acc_ac[16];
    uint32_t acc_ec[16];
    uint32_t acc_ir[16];
    uint32_t acc_mdr[16];
    uint32_t acc_carry;
    uint32_t acc_mem_wr;
    uint32_t acc_io;
} h10_telemetry_t;

typedef struct {
    uint16_t mem[H10_MEM_WORDS];
    uint32_t mem_words;
    uint16_t ac;
    uint16_t ec;
    uint16_t pc;
    uint16_t dsw;
    uint8_t  carry;
    uint8_t  int_enable;
    uint8_t  err_flags;
    bool     halted;
    bool     ext_enabled;

    h10_telemetry_t panel;

    h10_tty_port_t tty;
    uint8_t        tib;
    uint8_t        tif;
    uint8_t        tof;
    bool           tty_eof_halt;
    uint32_t       tty_idle_polls;

    const uint8_t *ptr_buf;
    size_t         ptr_len;
    size_t         ptr_pos;
    uint8_t        trb;
    uint8_t        trf;

    uint8_t *ptp_buf;
    size_t   ptp_len;
    size_t   ptp_cap;
    uint8_t  tpf;

    uint64_t inst_count;
} h10_cpu_t;

typedef struct {
    uint16_t origin;
    uint16_t entry;
    uint16_t word_count;
    bool     is_h10x;
} h10_bin_info_t;

bool     h10_mem_kw_valid(uint32_t kw);
uint16_t h10_mem_active_addr_mask(uint32_t mem_words);

void              h10_cpu_init(h10_cpu_t *cpu, bool ext_enabled);
void              h10_cpu_set_mem_words(h10_cpu_t *cpu, uint32_t words);
void              h10_cpu_set_ext_enabled(h10_cpu_t *cpu, bool ext_enabled);
void              h10_cpu_set_tty(h10_cpu_t *cpu, const h10_tty_port_t *port, bool eof_halt);
void              h10_cpu_reset(h10_cpu_t *cpu, uint16_t start_pc);
void              h10_cpu_free_io(h10_cpu_t *cpu);
h10_step_result_t h10_cpu_step(h10_cpu_t *cpu);

void h10_cpu_telemetry_reset_window(h10_cpu_t *cpu);
void h10_cpu_panel_set_pc(h10_cpu_t *cpu, uint16_t addr);
bool h10_cpu_panel_set_mar(h10_cpu_t *cpu, uint16_t addr);
bool h10_cpu_panel_examine(h10_cpu_t *cpu, uint16_t *out_word);
bool h10_cpu_panel_deposit(h10_cpu_t *cpu, uint16_t value);
void h10_cpu_panel_clear_err(h10_cpu_t *cpu);

int h10_bin_load_mem(const uint8_t *data, size_t len,
                     uint16_t *mem, uint32_t mem_words, uint16_t default_org,
                     bool force_raw, bool little_endian,
                     h10_bin_info_t *out_info);

int h10_bin_save_h10x(const char *path, const uint16_t *mem,
                      uint16_t origin, uint16_t entry, uint16_t word_count);

int h10_bin_save_raw(const char *path, const uint16_t *mem,
                     uint16_t origin, uint16_t word_count, bool little_endian);

#endif /* HITAC10_H */
