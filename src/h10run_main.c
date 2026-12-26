#include "hitac10.h"
#include "h10_disasm.h"
#include "h10_hal.h"
#include "h10_tty.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static void print_usage(void) {
    h10_out_str(
        "Usage: h10run [options] <program.bin>\n"
        "  -a <hex>          Load origin word address for raw binary (default: 0000)\n"
        "  -s <hex>          Override start PC word address (0000..7FFF)\n"
        "  -w <hex>          Front-panel Data Switch value (LDSW, default: 0000)\n"
        "  -M <kw>           Installed memory in K-words: 4, 8, 12, 16, 20, 24, 28, or 32 (default: 32)\n"
        "  -t <file>         Paper Tape Reader input file (PTR)\n"
        "  -p <file>         Paper Tape Punch output file (PTP)\n"
        "  --tty-in <file>   Connect TTY IN (KTI/RTI) to file (default: stdin)\n"
        "  --tty-out <file>  Connect TTY OUT (WTO) to file (default: stdout)\n"
        "  --tty-cr          ASR-33 newline translation (RX \\n->\\r, TX \\r/\\r\\n->\\n)\n"
        "  --tty-7bit        Mask TTY IN/OUT bytes to 7-bit ASCII (& 0x7F)\n"
        "  --tty-echo        Local echo TTY IN characters to TTY OUT\n"
        "  --tty-eof <hex>   Deliver byte <hex> (e.g. 04 or 00) when TTY IN hits EOF\n"
        "  --tty-eof-halt    Halt cleanly (exit 0) when CPU polls TTY IN after EOF\n"
        "  -m <num>          Max instruction limit (0 = unlimited)\n"
        "  -d                Start in interactive debugger/monitor\n"
        "  -v                Trace every executed instruction\n"
        "  -r                Dump registers on halt/exit\n"
        "  --raw             Force raw 16-bit binary (ignore H10X header)\n"
        "  --le              Little-endian raw binary\n"
        "  --basic           Basic HITAC 10 mode (disable extended EC instructions)\n"
    );
}

static bool parse_hex_range(const char *s, unsigned long max_val, uint16_t *out) {
    if (!s || !*s) return false;
    char *end = NULL;
    unsigned long v = strtoul(s, &end, 16);
    if (!end || *end != '\0' || v > max_val) return false;
    *out = (uint16_t)v;
    return true;
}

static void print_regs(const h10_cpu_t *cpu) {
    char dis[64];
    uint16_t pc = cpu->pc & H10_MEM_MASK;
    uint16_t w = ((uint32_t)pc < cpu->mem_words) ? cpu->mem[pc] : 0u;
    h10_disasm_inst(pc, w, dis, sizeof(dis));
    h10_outf("PC=%04X AC=%04X EC=%04X C=%u IE=%u ERR=%X [%04X: %s] (inst=%lu)\n",
             pc, cpu->ac, cpu->ec, cpu->carry, cpu->int_enable, cpu->err_flags,
             w, dis, (unsigned long)cpu->inst_count);
}

static void dump_mem(const h10_cpu_t *cpu, uint16_t addr, unsigned words) {
    for (unsigned i = 0; i < words; i += 8u) {
        uint16_t row = (uint16_t)((addr + i) & H10_MEM_MASK);
        h10_outf("%04X:", row);
        for (unsigned j = 0; j < 8u && (i + j) < words; ++j) {
            uint16_t a = (uint16_t)((row + j) & H10_MEM_MASK);
            if ((uint32_t)a < cpu->mem_words) h10_outf(" %04X", cpu->mem[a]);
            else                              h10_out_str(" ----");
        }
        h10_out_str("\n");
    }
}

static void run_debugger(h10_cpu_t *cpu, h10_tty_dev_t *tty, bool trace) {
    char line[128];
    int bp = -1;

    h10_outf("HITAC 10 Monitor (%uKW / %uKB, 0000-%04X). Type 'h' for help.\n",
             (unsigned)(cpu->mem_words / 1024u),
             (unsigned)((cpu->mem_words * 2u) / 1024u),
             (unsigned)(cpu->mem_words - 1u));
    print_regs(cpu);

    while (!h10_stop_requested()) {
        h10_out_str("h10> ");
        int n = h10_getline(line, sizeof(line));
        if (n < 0) break;

        char *p = line;
        while (*p && isspace((unsigned char)*p)) p++;
        if (*p == '\0') continue;

        char cmd = (char)tolower((unsigned char)*p++);
        while (*p && isspace((unsigned char)*p)) p++;

        if (cmd == 'q') {
            break;
        } else if (cmd == 'h' || cmd == '?') {
            h10_out_str(
                "  s [n]          Step 1 (or n) instructions\n"
                "  g [addr]       Run until HLT / breakpoint / stop\n"
                "  r              Show registers\n"
                "  m <addr> [n]   Dump memory words (hex addr 0000..7FFF, dec count)\n"
                "  u <addr> [n]   Disassemble memory words\n"
                "  e <addr> <val> Write 16-bit hex word to memory\n"
                "  w <val>        Set Data Switch (DSW)\n"
                "  b [addr]       Set/clear breakpoint\n"
                "  q              Quit\n"
            );
        } else if (cmd == 'r') {
            print_regs(cpu);
        } else if (cmd == 's') {
            unsigned cnt = (*p) ? (unsigned)strtoul(p, NULL, 10) : 1u;
            if (cnt == 0) cnt = 1u;
            for (unsigned i = 0; i < cnt && !h10_stop_requested(); ++i) {
                h10_step_result_t sr = h10_cpu_step(cpu);
                print_regs(cpu);
                if (sr != H10_STEP_OK) {
                    h10_outf("Stopped (status=%d)\n", (int)sr);
                    break;
                }
            }
        } else if (cmd == 'g') {
            uint16_t start = 0;
            if (*p && parse_hex_range(p, H10_MEM_MASK, &start)) {
                cpu->pc = start & H10_MEM_MASK;
                cpu->halted = false;
            }
            h10_tty_enter_run(tty);
            uint32_t slice = 0;
            while (!h10_stop_requested()) {
                if (bp >= 0 && (int)cpu->pc == bp && slice > 0) {
                    h10_outf("Breakpoint at %04X\n", (uint16_t)bp);
                    break;
                }
                if (trace) print_regs(cpu);
                h10_step_result_t sr = h10_cpu_step(cpu);
                if (sr != H10_STEP_OK) {
                    h10_outf("Stopped (status=%d)\n", (int)sr);
                    break;
                }
                if ((++slice & 1023u) == 0u) h10_yield();
            }
            h10_tty_leave_run(tty);
            print_regs(cpu);
        } else if (cmd == 'm') {
            unsigned long a = 0, cnt = 32;
            char *next = NULL;
            if (*p) a = strtoul(p, &next, 16);
            if (next && *next) cnt = strtoul(next, NULL, 10);
            dump_mem(cpu, (uint16_t)(a & H10_MEM_MASK), (unsigned)cnt);
        } else if (cmd == 'u') {
            unsigned long a = cpu->pc, cnt = 16;
            char *next = NULL;
            if (*p) a = strtoul(p, &next, 16);
            if (next && *next) cnt = strtoul(next, NULL, 10);
            for (unsigned i = 0; i < cnt; ++i) {
                uint16_t wa = (uint16_t)((a + i) & H10_MEM_MASK);
                uint16_t w = ((uint32_t)wa < cpu->mem_words) ? cpu->mem[wa] : 0u;
                char dis[64];
                h10_disasm_inst(wa, w, dis, sizeof(dis));
                h10_outf("%04X: %04X  %s\n", wa, w, dis);
            }
        } else if (cmd == 'e') {
            char *next = NULL;
            unsigned long a = strtoul(p, &next, 16);
            if (next && *next) {
                unsigned long v = strtoul(next, NULL, 16);
                uint16_t wa = (uint16_t)(a & H10_MEM_MASK);
                if ((uint32_t)wa >= cpu->mem_words) {
                    h10_outf("Address %04X out of installed %uKW range\n",
                             wa, (unsigned)(cpu->mem_words / 1024u));
                } else {
                    cpu->mem[wa] = (uint16_t)(v & 0xFFFFu);
                    h10_outf("%04X <- %04X\n", wa, (uint16_t)(v & 0xFFFFu));
                }
            }
        } else if (cmd == 'w') {
            uint16_t v = 0;
            if (parse_hex_range(p, 0xFFFFul, &v)) {
                cpu->dsw = v;
                h10_outf("DSW=%04X\n", cpu->dsw);
            }
        } else if (cmd == 'b') {
            uint16_t v = 0;
            if (*p && parse_hex_range(p, H10_MEM_MASK, &v)) {
                bp = (int)(v & H10_MEM_MASK);
                h10_outf("Breakpoint set at %04X\n", (uint16_t)bp);
            } else {
                bp = -1;
                h10_out_str("Breakpoint cleared\n");
            }
        } else {
            h10_out_str("Unknown command (type 'h').\n");
        }
    }
}

static int app_run(int argc, char **argv) {
    const char *bin_path = NULL;
    const char *ptr_path = NULL;
    const char *ptp_path = NULL;
    uint16_t org = 0x0000u;
    uint16_t start_pc = 0x0000u;
    uint16_t dsw = 0x0000u;
    uint32_t mem_words = H10_MEM_WORDS; /* Default 32K words */
    bool has_start = false;
    bool force_raw = false;
    bool little_endian = false;
    bool ext_enabled = true;
    bool debug_mode = false;
    bool trace_mode = false;
    bool dump_regs = false;
    uint64_t max_steps = 0;

    h10_tty_config_t tty_cfg;
    h10_tty_config_default(&tty_cfg);

    for (int i = 1; i < argc; ++i) {
        const char *a = argv[i];
        if (strcmp(a, "-h") == 0 || strcmp(a, "--help") == 0) {
            print_usage();
            return 0;
        } else if (strcmp(a, "-a") == 0 && i + 1 < argc) {
            if (!parse_hex_range(argv[++i], H10_MEM_MASK, &org)) {
                h10_errf("h10run: invalid -a (expected 0000..7FFF)\n");
                return 1;
            }
        } else if (strcmp(a, "-s") == 0 && i + 1 < argc) {
            if (!parse_hex_range(argv[++i], H10_MEM_MASK, &start_pc)) {
                h10_errf("h10run: invalid -s (expected 0000..7FFF)\n");
                return 1;
            }
            has_start = true;
        } else if (strcmp(a, "-w") == 0 && i + 1 < argc) {
            if (!parse_hex_range(argv[++i], 0xFFFFul, &dsw)) {
                h10_errf("h10run: invalid -w\n");
                return 1;
            }
        } else if (strcmp(a, "-M") == 0 && i + 1 < argc) {
            unsigned long kw = strtoul(argv[++i], NULL, 10);
            if (!h10_mem_kw_valid((uint32_t)kw)) {
                h10_errf("h10run: invalid -M value (allowed: 4, 8, 12, 16, 20, 24, 28, 32)\n");
                return 1;
            }
            mem_words = (uint32_t)(kw * 1024ul);
        } else if (strcmp(a, "-t") == 0 && i + 1 < argc) {
            ptr_path = argv[++i];
        } else if (strcmp(a, "-p") == 0 && i + 1 < argc) {
            ptp_path = argv[++i];
        } else if (strcmp(a, "--tty-in") == 0 && i + 1 < argc) {
            tty_cfg.in_file = argv[++i];
        } else if (strcmp(a, "--tty-out") == 0 && i + 1 < argc) {
            tty_cfg.out_file = argv[++i];
        } else if (strcmp(a, "--tty-cr") == 0) {
            tty_cfg.cr_mode = true;
        } else if (strcmp(a, "--tty-7bit") == 0) {
            tty_cfg.mask_7bit = true;
        } else if (strcmp(a, "--tty-echo") == 0) {
            tty_cfg.local_echo = true;
        } else if (strcmp(a, "--tty-eof") == 0 && i + 1 < argc) {
            uint16_t b = 0;
            if (!parse_hex_range(argv[++i], 0xFFul, &b)) {
                h10_errf("h10run: invalid --tty-eof (expected 00..FF)\n");
                return 1;
            }
            tty_cfg.eof_char = (int)b;
        } else if (strcmp(a, "--tty-eof-halt") == 0) {
            tty_cfg.eof_halt = true;
        } else if (strcmp(a, "-m") == 0 && i + 1 < argc) {
            max_steps = strtoull(argv[++i], NULL, 10);
        } else if (strcmp(a, "-d") == 0 || strcmp(a, "--debug") == 0) {
            debug_mode = true;
        } else if (strcmp(a, "-v") == 0 || strcmp(a, "--trace") == 0) {
            trace_mode = true;
        } else if (strcmp(a, "-r") == 0 || strcmp(a, "--regs") == 0) {
            dump_regs = true;
        } else if (strcmp(a, "--raw") == 0) {
            force_raw = true;
        } else if (strcmp(a, "--le") == 0) {
            little_endian = true;
        } else if (strcmp(a, "--basic") == 0) {
            ext_enabled = false;
        } else if (a[0] == '-') {
            h10_errf("h10run: unknown option '%s'\n", a);
            return 1;
        } else {
            bin_path = a;
        }
    }

    if (!bin_path) {
        print_usage();
        return 1;
    }

    h10_cpu_t *cpu = (h10_cpu_t *)calloc(1, sizeof(h10_cpu_t));
    if (!cpu) {
        h10_errf("h10run: out of memory\n");
        return 1;
    }
    h10_cpu_init(cpu, ext_enabled);
    h10_cpu_set_mem_words(cpu, mem_words);
    cpu->dsw = dsw;

    h10_tty_dev_t tty;
    if (h10_tty_open(&tty, &tty_cfg) != 0) {
        h10_errf("h10run: cannot open TTY input '%s'\n", tty_cfg.in_file ? tty_cfg.in_file : "stdin");
        free(cpu);
        return 1;
    }
    h10_tty_attach(&tty, cpu);

    uint8_t *raw = NULL;
    size_t raw_len = 0;
    if (h10_read_file(bin_path, &raw, &raw_len) != 0) {
        h10_errf("h10run: cannot read '%s'\n", bin_path);
        h10_tty_close(&tty);
        free(cpu);
        return 1;
    }

    h10_bin_info_t info;
    int lrc = h10_bin_load_mem(raw, raw_len, cpu->mem, cpu->mem_words,
                               org, force_raw, little_endian, &info);
    free(raw);
    if (lrc != 0) {
        h10_errf("h10run: invalid binary image '%s' (err=%d)\n", bin_path, lrc);
        h10_tty_close(&tty);
        free(cpu);
        return 1;
    }

    uint8_t *ptr_data = NULL;
    if (ptr_path) {
        size_t plen = 0;
        if (h10_read_file(ptr_path, &ptr_data, &plen) != 0) {
            h10_errf("h10run: cannot read tape '%s'\n", ptr_path);
            h10_tty_close(&tty);
            free(cpu);
            return 1;
        }
        cpu->ptr_buf = ptr_data;
        cpu->ptr_len = plen;
        cpu->ptr_pos = 0;
    }

    h10_cpu_reset(cpu, has_start ? start_pc : info.entry);

    int exit_code = 0;
    if (debug_mode) {
        run_debugger(cpu, &tty, trace_mode);
    } else {
        h10_tty_enter_run(&tty);
        uint32_t slice = 0;
        while (true) {
            if ((slice & 1023u) == 0u) {
                if (h10_stop_requested()) {
                    h10_errf("\nh10run: stopped at PC=%04X\n", cpu->pc);
                    exit_code = 130;
                    break;
                }
                if (slice > 0) h10_yield();
            }
            if (trace_mode) print_regs(cpu);

            h10_step_result_t sr = h10_cpu_step(cpu);
            slice++;

            if (sr == H10_STEP_HALT || sr == H10_STEP_TTY_EOF) {
                break;
            } else if (sr == H10_STEP_OPCODE_ERR) {
                uint16_t fault_pc = (uint16_t)((cpu->pc - 1u) & H10_MEM_MASK);
                uint16_t fault_ir = ((uint32_t)fault_pc < cpu->mem_words) ? cpu->mem[fault_pc] : 0u;
                h10_errf("\nh10run: opcode error at PC=%04X (IR=%04X)\n", fault_pc, fault_ir);
                exit_code = 2;
                break;
            } else if (sr == H10_STEP_ADDR_ERR) {
                h10_errf("\nh10run: address error at PC=%04X\n",
                         (uint16_t)((cpu->pc - 1u) & H10_MEM_MASK));
                exit_code = 3;
                break;
            }

            if (max_steps > 0 && cpu->inst_count >= max_steps) {
                h10_errf("\nh10run: step limit (%lu) reached at PC=%04X\n",
                         (unsigned long)max_steps, cpu->pc);
                exit_code = 4;
                break;
            }
        }
        h10_tty_leave_run(&tty);
        if (dump_regs) print_regs(cpu);
    }

    if (h10_tty_close(&tty) != 0) {
        h10_errf("h10run: failed to write TTY output file '%s'\n", tty_cfg.out_file);
        exit_code = 1;
    }

    if (ptp_path && cpu->ptp_len > 0) {
        if (h10_write_file(ptp_path, cpu->ptp_buf, cpu->ptp_len) != 0) {
            h10_errf("h10run: failed to write punch file '%s'\n", ptp_path);
            exit_code = 1;
        }
    }

    if (ptr_data) free(ptr_data);
    h10_cpu_free_io(cpu);
    free(cpu);
    return exit_code;
}

#ifdef HITAC10_HOST_CLI
int main(int argc, char **argv) {
    h10_hal_init(NULL);
    return app_run(argc, argv);
}
#else
#include "sgx_api.h"
int sgx_main(const sgx_api_t *api, int argc, char **argv) {
    h10_hal_init(api);
    return app_run(argc, argv);
}
#endif
