#include "hitac10.h"
#include "h10_hal.h"

#include <stdlib.h>
#include <string.h>

static int default_tty_rx(void *ctx) {
    (void)ctx;
    int c = h10_stdin_read_byte();
    if (c == H10_STDIN_EOF)   return H10_TTY_RX_EOF;
    if (c == H10_STDIN_EMPTY) return H10_TTY_RX_EMPTY;
    return c;
}

static void default_tty_tx(void *ctx, uint8_t b) {
    (void)ctx;
    char ch = (char)b;
    h10_out(&ch, 1u);
}

bool h10_mem_kw_valid(uint32_t kw) {
    return (kw >= H10_MEM_MIN_KW && kw <= H10_MEM_MAX_KW && (kw % H10_MEM_STEP_KW) == 0u);
}

uint16_t h10_mem_active_addr_mask(uint32_t mem_words) {
    if (mem_words <= 4096u)  return 0x0FFFu;
    if (mem_words <= 8192u)  return 0x1FFFu;
    if (mem_words <= 16384u) return 0x3FFFu;
    return 0x7FFFu;
}

void h10_cpu_telemetry_reset_window(h10_cpu_t *cpu) {
    if (!cpu) return;
    cpu->panel.sample_count = 0;
    memset(cpu->panel.acc_pc,  0, sizeof(cpu->panel.acc_pc));
    memset(cpu->panel.acc_ac,  0, sizeof(cpu->panel.acc_ac));
    memset(cpu->panel.acc_ec,  0, sizeof(cpu->panel.acc_ec));
    memset(cpu->panel.acc_ir,  0, sizeof(cpu->panel.acc_ir));
    memset(cpu->panel.acc_mdr, 0, sizeof(cpu->panel.acc_mdr));
    cpu->panel.acc_carry  = 0;
    cpu->panel.acc_mem_wr = 0;
    cpu->panel.acc_io     = 0;
}

static void telemetry_sample(h10_cpu_t *cpu, bool is_io) {
    h10_telemetry_t *t = &cpu->panel;
    t->sample_count++;
    uint16_t pc_v  = t->last_pc & H10_MEM_MASK;
    uint16_t ac_v  = cpu->ac;
    uint16_t ec_v  = cpu->ec;
    uint16_t ir_v  = t->ir;
    uint16_t mdr_v = t->mdr;

    for (unsigned i = 0; i < 15u; ++i) {
        if ((pc_v >> i) & 1u) t->acc_pc[i]++;
    }
    for (unsigned i = 0; i < 16u; ++i) {
        if ((ac_v  >> i) & 1u) t->acc_ac[i]++;
        if ((ec_v  >> i) & 1u) t->acc_ec[i]++;
        if ((ir_v  >> i) & 1u) t->acc_ir[i]++;
        if ((mdr_v >> i) & 1u) t->acc_mdr[i]++;
    }
    if (cpu->carry)        t->acc_carry++;
    if (t->last_mem_write) t->acc_mem_wr++;
    if (is_io)             t->acc_io++;
}

static inline uint16_t mem_read(h10_cpu_t *cpu, uint16_t addr) {
    uint16_t v = cpu->mem[addr];
    cpu->panel.mar = addr;
    cpu->panel.mdr = v;
    cpu->panel.last_mem_write = false;
    return v;
}

static inline void mem_write(h10_cpu_t *cpu, uint16_t addr, uint16_t val) {
    cpu->mem[addr] = val;
    cpu->panel.mar = addr;
    cpu->panel.mdr = val;
    cpu->panel.last_mem_write = true;
}

void h10_cpu_init(h10_cpu_t *cpu, bool ext_enabled) {
    memset(cpu, 0, sizeof(*cpu));
    cpu->mem_words = H10_MEM_WORDS;
    cpu->ext_enabled = ext_enabled;
    cpu->tty.rx_poll = default_tty_rx;
    cpu->tty.tx_byte = default_tty_tx;
    cpu->tty.ctx     = NULL;
    cpu->tof = 1u;
    cpu->tpf = 1u;
}

void h10_cpu_set_mem_words(h10_cpu_t *cpu, uint32_t words) {
    if (!cpu) return;
    uint32_t kw = words / 1024u;
    if (kw < H10_MEM_MIN_KW) kw = H10_MEM_MIN_KW;
    if (kw > H10_MEM_MAX_KW) kw = H10_MEM_MAX_KW;
    kw = ((kw + H10_MEM_STEP_KW - 1u) / H10_MEM_STEP_KW) * H10_MEM_STEP_KW;
    if (kw > H10_MEM_MAX_KW) kw = H10_MEM_MAX_KW;
    cpu->mem_words = kw * 1024u;
}

void h10_cpu_set_ext_enabled(h10_cpu_t *cpu, bool ext_enabled) {
    if (!cpu) return;
    cpu->ext_enabled = ext_enabled;
}

void h10_cpu_set_tty(h10_cpu_t *cpu, const h10_tty_port_t *port, bool eof_halt) {
    if (!cpu) return;
    if (port) {
        cpu->tty = *port;
    } else {
        cpu->tty.rx_poll = default_tty_rx;
        cpu->tty.tx_byte = default_tty_tx;
        cpu->tty.ctx     = NULL;
    }
    cpu->tty_eof_halt = eof_halt;
}

void h10_cpu_reset(h10_cpu_t *cpu, uint16_t start_pc) {
    cpu->ac = 0;
    cpu->ec = 0;
    cpu->pc = start_pc & H10_MEM_MASK;
    cpu->carry = 0;
    cpu->int_enable = 0;
    cpu->err_flags = 0;
    cpu->halted = false;
    cpu->tib = 0;
    cpu->tif = 0;
    cpu->tof = 1u;
    cpu->tty_idle_polls = 0;
    cpu->trb = 0;
    cpu->trf = 0;
    cpu->tpf = 1u;
    cpu->inst_count = 0;

    cpu->panel.last_pc = cpu->pc;
    cpu->panel.mar = cpu->pc;
    cpu->panel.ir  = ((uint32_t)cpu->pc < cpu->mem_words) ? cpu->mem[cpu->pc] : 0u;
    cpu->panel.mdr = cpu->panel.ir;
    cpu->panel.last_mem_write = false;
    cpu->panel.last_skipped   = false;
    cpu->panel.running        = false;
    h10_cpu_telemetry_reset_window(cpu);
}

void h10_cpu_panel_set_pc(h10_cpu_t *cpu, uint16_t addr) {
    if (!cpu) return;
    uint16_t a = addr & H10_MEM_MASK;
    cpu->pc = a;
    cpu->halted = false;
    cpu->panel.last_pc = a;
    cpu->panel.mar = a;
    if ((uint32_t)a < cpu->mem_words) {
        cpu->panel.ir  = cpu->mem[a];
        cpu->panel.mdr = cpu->mem[a];
    } else {
        cpu->panel.ir  = 0;
        cpu->panel.mdr = 0;
        cpu->err_flags |= H10_ERR_AE;
    }
    cpu->panel.last_mem_write = false;
}

bool h10_cpu_panel_set_mar(h10_cpu_t *cpu, uint16_t addr) {
    if (!cpu) return false;
    uint16_t a = addr & H10_MEM_MASK;
    cpu->panel.mar = a;
    cpu->panel.last_mem_write = false;
    if ((uint32_t)a >= cpu->mem_words) {
        cpu->panel.mdr = 0;
        cpu->err_flags |= H10_ERR_AE;
        return false;
    }
    cpu->panel.mdr = cpu->mem[a];
    return true;
}

bool h10_cpu_panel_examine(h10_cpu_t *cpu, uint16_t *out_word) {
    if (!cpu) return false;
    uint16_t a = cpu->panel.mar & H10_MEM_MASK;
    if ((uint32_t)a >= cpu->mem_words) {
        cpu->panel.mdr = 0;
        cpu->err_flags |= H10_ERR_AE;
        return false;
    }
    uint16_t v = cpu->mem[a];
    cpu->panel.mdr = v;
    cpu->panel.last_mem_write = false;
    if (out_word) *out_word = v;
    uint32_t next = (uint32_t)a + 1u;
    if (next >= cpu->mem_words) next = 0u;
    cpu->panel.mar = (uint16_t)next;
    return true;
}

bool h10_cpu_panel_deposit(h10_cpu_t *cpu, uint16_t value) {
    if (!cpu) return false;
    uint16_t a = cpu->panel.mar & H10_MEM_MASK;
    if ((uint32_t)a >= cpu->mem_words) {
        cpu->err_flags |= H10_ERR_AE;
        return false;
    }
    cpu->mem[a] = value;
    cpu->panel.mdr = value;
    cpu->panel.last_mem_write = true;
    uint32_t next = (uint32_t)a + 1u;
    if (next >= cpu->mem_words) next = 0u;
    cpu->panel.mar = (uint16_t)next;
    return true;
}

void h10_cpu_panel_clear_err(h10_cpu_t *cpu) {
    if (!cpu) return;
    cpu->err_flags = 0;
}

void h10_cpu_free_io(h10_cpu_t *cpu) {
    if (cpu->ptp_buf) {
        free(cpu->ptp_buf);
        cpu->ptp_buf = NULL;
    }
    cpu->ptp_len = 0;
    cpu->ptp_cap = 0;
}

static bool ptp_push(h10_cpu_t *cpu, uint8_t byte) {
    if (cpu->ptp_len >= cpu->ptp_cap) {
        size_t ncap = (cpu->ptp_cap == 0) ? 1024u : cpu->ptp_cap * 2u;
        uint8_t *nb = (uint8_t *)realloc(cpu->ptp_buf, ncap);
        if (!nb) return false;
        cpu->ptp_buf = nb;
        cpu->ptp_cap = ncap;
    }
    cpu->ptp_buf[cpu->ptp_len++] = byte;
    return true;
}

static bool tty_poll(h10_cpu_t *cpu, bool check_eof_halt) {
    if (!cpu->tif && cpu->tty.rx_poll) {
        int ch = cpu->tty.rx_poll(cpu->tty.ctx);
        if (ch >= 0) {
            cpu->tib = (uint8_t)(ch & 0xFF);
            cpu->tif = 1u;
            cpu->tty_idle_polls = 0;
            return false;
        }
        if (ch == H10_TTY_RX_EOF && check_eof_halt && cpu->tty_eof_halt) {
            return true;
        }
        cpu->tty_idle_polls++;
        if ((cpu->tty_idle_polls & 63u) == 0u) {
            h10_yield();
            if (!cpu->panel.running) {
                h10_sleep_us(500u);
            }
        }
    }
    return false;
}

static void tty_write(h10_cpu_t *cpu, uint8_t b) {
    if (cpu->tty.tx_byte) {
        cpu->tty.tx_byte(cpu->tty.ctx, b);
    } else {
        default_tty_tx(NULL, b);
    }
}

static bool calc_ea(h10_cpu_t *cpu, uint16_t inst_pc, uint16_t ir, uint16_t *out_ea) {
    uint32_t limit = cpu->mem_words ? cpu->mem_words : H10_MEM_WORDS;
    uint16_t off = ir & H10_OFF_MASK;
    uint16_t ea = (ir & 0x0200u) ? (uint16_t)((inst_pc & H10_PAGE_MASK) | off) : off;

    if (ir & 0x0400u) {
        for (int depth = 0; depth < H10_MAX_INDIRECT; ++depth) {
            if ((uint32_t)ea >= limit) {
                cpu->panel.mar = ea;
                cpu->err_flags |= H10_ERR_AE;
                return false;
            }
            uint16_t ptr = mem_read(cpu, ea);
            uint16_t next = ptr & H10_MEM_MASK;
            if ((uint32_t)next >= limit) {
                cpu->panel.mar = next;
                cpu->err_flags |= H10_ERR_AE;
                return false;
            }
            ea = next;
            if ((ptr & 0x8000u) == 0) {
                *out_ea = ea;
                return true;
            }
        }
        cpu->panel.mar = ea;
        cpu->err_flags |= H10_ERR_AE;
        return false;
    }

    if ((uint32_t)ea >= limit) {
        cpu->panel.mar = ea;
        cpu->err_flags |= H10_ERR_AE;
        return false;
    }
    *out_ea = ea;
    return true;
}

static h10_step_result_t exec_ctrl(h10_cpu_t *cpu, uint16_t ir) {
    switch (ir) {
        case 0x6800u: return H10_STEP_OK;
        case 0x6900u: cpu->ac = (uint16_t)(cpu->carry & 1u); return H10_STEP_OK;
        case 0x6A00u: cpu->carry = (uint8_t)(cpu->ac & 1u);  return H10_STEP_OK;
        case 0x6B00u: cpu->ac = cpu->dsw;                    return H10_STEP_OK;
        case 0x6C00u: cpu->int_enable = 1u;                  return H10_STEP_OK;
        case 0x6D00u: cpu->int_enable = 0u;                  return H10_STEP_OK;
        case 0x6F00u:
            cpu->halted = true;
            cpu->panel.running = false;
            return H10_STEP_HALT;
        default: break;
    }

    if ((ir & 0x07C0u) == 0x0040u) {
        bool cond = false;
        if (ir & 0x0001u) cond = cond || (cpu->carry != 0);
        if (ir & 0x0002u) cond = cond || (cpu->ac == 0);
        if (ir & 0x0004u) cond = cond || ((cpu->ac & 0x8000u) != 0);
        if (ir & 0x0020u) cond = !cond;
        if (cond) {
            cpu->pc = (uint16_t)((cpu->pc + 1u) & H10_MEM_MASK);
            cpu->panel.last_skipped = true;
        }
        return H10_STEP_OK;
    }

    if ((ir & 0x0780u) == 0x0080u) {
        uint8_t mask = (uint8_t)(ir & 0x000Fu);
        bool cond = (cpu->err_flags & mask) != 0;
        if (ir & 0x0020u) cond = !cond;
        if (ir & 0x0040u) cpu->err_flags &= (uint8_t)~mask;
        if (cond) {
            cpu->pc = (uint16_t)((cpu->pc + 1u) & H10_MEM_MASK);
            cpu->panel.last_skipped = true;
        }
        return H10_STEP_OK;
    }

    cpu->err_flags |= H10_ERR_OE;
    return H10_STEP_OPCODE_ERR;
}

static h10_step_result_t exec_io(h10_cpu_t *cpu, uint16_t ir) {
    bool clear_ac = (ir & 0x0010u) != 0;
    uint16_t base = ir & (uint16_t)~0x0010u;

    switch (base) {
        case 0x7021u:
            if (cpu->trf) {
                cpu->pc = (uint16_t)((cpu->pc + 1u) & H10_MEM_MASK);
                cpu->panel.last_skipped = true;
            }
            return H10_STEP_OK;
        case 0x7022u:
            if (clear_ac) cpu->ac = 0;
            cpu->ac = (uint16_t)((cpu->ac & 0xFF00u) | ((cpu->ac | cpu->trb) & 0x00FFu));
            cpu->trf = 0;
            return H10_STEP_OK;
        case 0x7024u:
            cpu->trf = 0;
            cpu->trb = 0;
            if (cpu->ptr_buf && cpu->ptr_pos < cpu->ptr_len) {
                cpu->trb = cpu->ptr_buf[cpu->ptr_pos++];
                cpu->trf = 1u;
            }
            return H10_STEP_OK;
        case 0x7028u:
            if (clear_ac) cpu->ac = 0;
            if (!cpu->ptr_buf || cpu->ptr_pos >= cpu->ptr_len) cpu->ac |= 0x0001u;
            return H10_STEP_OK;

        case 0x7041u:
            if (cpu->tpf) {
                cpu->pc = (uint16_t)((cpu->pc + 1u) & H10_MEM_MASK);
                cpu->panel.last_skipped = true;
            }
            return H10_STEP_OK;
        case 0x7042u:
            cpu->tpf = 0;
            return H10_STEP_OK;
        case 0x7044u:
        case 0x7046u:
            ptp_push(cpu, (uint8_t)(cpu->ac & 0xFFu));
            cpu->tpf = 1u;
            return H10_STEP_OK;
        case 0x7048u:
            if (clear_ac) cpu->ac = 0;
            return H10_STEP_OK;

        case 0x7061u:
            if (tty_poll(cpu, true)) {
                cpu->halted = true;
                cpu->panel.running = false;
                return H10_STEP_TTY_EOF;
            }
            if (cpu->tif) {
                cpu->pc = (uint16_t)((cpu->pc + 1u) & H10_MEM_MASK);
                cpu->panel.last_skipped = true;
            }
            return H10_STEP_OK;
        case 0x7062u:
            cpu->tif = 0;
            if (tty_poll(cpu, true)) {
                cpu->halted = true;
                cpu->panel.running = false;
                return H10_STEP_TTY_EOF;
            }
            return H10_STEP_OK;
        case 0x7064u:
            if (clear_ac) cpu->ac = 0;
            cpu->ac = (uint16_t)((cpu->ac & 0xFF00u) | ((cpu->ac | cpu->tib) & 0x00FFu));
            cpu->tif = 0;
            cpu->tty_idle_polls = 0;
            return H10_STEP_OK;
        case 0x7066u:
            if (clear_ac) cpu->ac = 0;
            cpu->ac = (uint16_t)((cpu->ac & 0xFF00u) | ((cpu->ac | cpu->tib) & 0x00FFu));
            cpu->tif = 0;
            cpu->tty_idle_polls = 0;
            tty_poll(cpu, false);
            return H10_STEP_OK;

        case 0x7081u:
            if (cpu->tof) {
                cpu->pc = (uint16_t)((cpu->pc + 1u) & H10_MEM_MASK);
                cpu->panel.last_skipped = true;
            }
            return H10_STEP_OK;
        case 0x7082u:
            cpu->tof = 0;
            return H10_STEP_OK;
        case 0x7084u:
        case 0x7086u:
        case 0x7068u:
            tty_write(cpu, (uint8_t)(cpu->ac & 0xFFu));
            cpu->tof = 1u;
            return H10_STEP_OK;

        default:
            cpu->err_flags |= H10_ERR_OE;
            return H10_STEP_OPCODE_ERR;
    }
}

h10_step_result_t h10_cpu_step(h10_cpu_t *cpu) {
    if (cpu->halted) return H10_STEP_HALT;

    uint32_t limit = cpu->mem_words ? cpu->mem_words : H10_MEM_WORDS;
    uint16_t inst_pc = cpu->pc & H10_MEM_MASK;
    cpu->panel.last_pc = inst_pc;
    cpu->panel.last_skipped = false;
    cpu->panel.last_mem_write = false;

    if ((uint32_t)inst_pc >= limit) {
        cpu->panel.mar = inst_pc;
        cpu->panel.mdr = 0;
        cpu->err_flags |= H10_ERR_AE;
        cpu->panel.running = false;
        telemetry_sample(cpu, false);
        return H10_STEP_ADDR_ERR;
    }

    uint16_t ir = mem_read(cpu, inst_pc);
    cpu->panel.ir = ir;
    cpu->pc = (uint16_t)((inst_pc + 1u) & H10_MEM_MASK);
    cpu->inst_count++;

    uint16_t op = (ir >> 11) & 0x1Fu;
    uint16_t ea = 0;
    bool is_io = (op == H10_OP_IO);
    h10_step_result_t sr = H10_STEP_OK;

    switch (op) {
        case H10_OP_L:
            if (!calc_ea(cpu, inst_pc, ir, &ea)) { sr = H10_STEP_ADDR_ERR; break; }
            cpu->ac = mem_read(cpu, ea);
            break;

        case H10_OP_A: {
            if (!calc_ea(cpu, inst_pc, ir, &ea)) { sr = H10_STEP_ADDR_ERR; break; }
            uint32_t sum = (uint32_t)cpu->ac + (uint32_t)mem_read(cpu, ea);
            cpu->carry = (uint8_t)((sum >> 16) & 1u);
            cpu->ac = (uint16_t)(sum & 0xFFFFu);
            break;
        }

        case H10_OP_S: {
            if (!calc_ea(cpu, inst_pc, ir, &ea)) { sr = H10_STEP_ADDR_ERR; break; }
            uint16_t v = mem_read(cpu, ea);
            uint32_t res = (uint32_t)cpu->ac + (uint32_t)(uint16_t)(~v) + 1u;
            cpu->carry = (uint8_t)((res >> 16) & 1u);
            cpu->ac = (uint16_t)(res & 0xFFFFu);
            break;
        }

        case H10_OP_N:
            if (!calc_ea(cpu, inst_pc, ir, &ea)) { sr = H10_STEP_ADDR_ERR; break; }
            cpu->ac &= mem_read(cpu, ea);
            break;

        case H10_OP_X:
            if (!calc_ea(cpu, inst_pc, ir, &ea)) { sr = H10_STEP_ADDR_ERR; break; }
            cpu->ac ^= mem_read(cpu, ea);
            break;

        case H10_OP_O:
            if (!calc_ea(cpu, inst_pc, ir, &ea)) { sr = H10_STEP_ADDR_ERR; break; }
            cpu->ac |= mem_read(cpu, ea);
            break;

        case H10_OP_ST:
            if (!calc_ea(cpu, inst_pc, ir, &ea)) { sr = H10_STEP_ADDR_ERR; break; }
            mem_write(cpu, ea, cpu->ac);
            break;

        case H10_OP_B:
            if (!calc_ea(cpu, inst_pc, ir, &ea)) { sr = H10_STEP_ADDR_ERR; break; }
            cpu->panel.mar = ea;
            cpu->pc = ea & H10_MEM_MASK;
            break;

        case H10_OP_BAL:
            if (!calc_ea(cpu, inst_pc, ir, &ea)) { sr = H10_STEP_ADDR_ERR; break; }
            mem_write(cpu, ea, cpu->pc);
            cpu->pc = (uint16_t)((ea + 1u) & H10_MEM_MASK);
            break;

        case H10_OP_KCT: {
            if (!calc_ea(cpu, inst_pc, ir, &ea)) { sr = H10_STEP_ADDR_ERR; break; }
            uint16_t nv = (uint16_t)(mem_read(cpu, ea) + 1u);
            mem_write(cpu, ea, nv);
            if (nv == 0) {
                cpu->pc = (uint16_t)((cpu->pc + 1u) & H10_MEM_MASK);
                cpu->panel.last_skipped = true;
            }
            break;
        }

        case H10_OP_CTRL:
            sr = exec_ctrl(cpu, ir);
            break;

        case H10_OP_IO:
            sr = exec_io(cpu, ir);
            break;

        case H10_OP_SRL:
        case H10_OP_SLL:
        case H10_OP_SRA:
        case H10_OP_SLA: {
            if ((ir & 0x07F0u) != 0) {
                cpu->err_flags |= H10_ERR_OE;
                sr = H10_STEP_OPCODE_ERR;
                break;
            }
            unsigned n = ir & 0x0Fu;
            if (n == 0) n = 16u;
            if (op == H10_OP_SRL) {
                cpu->ac = (n >= 16u) ? 0u : (uint16_t)(cpu->ac >> n);
            } else if (op == H10_OP_SLL) {
                cpu->ac = (n >= 16u) ? 0u : (uint16_t)(cpu->ac << n);
            } else if (op == H10_OP_SRA) {
                int16_t s = (int16_t)cpu->ac;
                cpu->ac = (uint16_t)((n >= 16u) ? ((s < 0) ? -1 : 0) : (s >> n));
                cpu->carry = 0;
            } else {
                uint8_t ovf = 0;
                uint16_t v = cpu->ac;
                for (unsigned i = 0; i < n; ++i) {
                    if (((v >> 15) ^ (v >> 14)) & 1u) ovf = 1u;
                    v = (uint16_t)((v & 0x8000u) | ((v << 1) & 0x7FFFu));
                }
                cpu->ac = v;
                cpu->carry = ovf;
            }
            break;
        }

        case H10_OP_SE:
        case H10_OP_SRDL:
        case H10_OP_SLDL:
        case H10_OP_SRDA:
        case H10_OP_SLDA:
        case H10_OP_LE:
        case H10_OP_LD:
        case H10_OP_AD:
        case H10_OP_SD:
        case H10_OP_M:
        case H10_OP_D:
        case H10_OP_STE:
        case H10_OP_STD:
            if (!cpu->ext_enabled) {
                cpu->err_flags |= H10_ERR_OE;
                sr = H10_STEP_OPCODE_ERR;
                break;
            }
            switch (op) {
                case H10_OP_SE:
                    if (!calc_ea(cpu, inst_pc, ir, &ea)) { sr = H10_STEP_ADDR_ERR; break; }
                    cpu->panel.mar = ea;
                    cpu->ec = ea;
                    break;
                case H10_OP_LE:
                    if (!calc_ea(cpu, inst_pc, ir, &ea)) { sr = H10_STEP_ADDR_ERR; break; }
                    cpu->ec = mem_read(cpu, ea);
                    break;
                case H10_OP_STE:
                    if (!calc_ea(cpu, inst_pc, ir, &ea)) { sr = H10_STEP_ADDR_ERR; break; }
                    mem_write(cpu, ea, cpu->ec);
                    break;
                case H10_OP_LD:
                    if (!calc_ea(cpu, inst_pc, ir, &ea)) { sr = H10_STEP_ADDR_ERR; break; }
                    if ((uint32_t)ea + 1u >= limit) {
                        cpu->panel.mar = (uint16_t)(ea + 1u);
                        cpu->err_flags |= H10_ERR_AE;
                        sr = H10_STEP_ADDR_ERR;
                        break;
                    }
                    cpu->ac = mem_read(cpu, ea);
                    cpu->ec = mem_read(cpu, (uint16_t)(ea + 1u));
                    break;
                case H10_OP_STD:
                    if (!calc_ea(cpu, inst_pc, ir, &ea)) { sr = H10_STEP_ADDR_ERR; break; }
                    if ((uint32_t)ea + 1u >= limit) {
                        cpu->panel.mar = (uint16_t)(ea + 1u);
                        cpu->err_flags |= H10_ERR_AE;
                        sr = H10_STEP_ADDR_ERR;
                        break;
                    }
                    mem_write(cpu, ea, cpu->ac);
                    mem_write(cpu, (uint16_t)(ea + 1u), cpu->ec);
                    break;
                case H10_OP_AD: {
                    if (!calc_ea(cpu, inst_pc, ir, &ea)) { sr = H10_STEP_ADDR_ERR; break; }
                    if ((uint32_t)ea + 1u >= limit) {
                        cpu->panel.mar = (uint16_t)(ea + 1u);
                        cpu->err_flags |= H10_ERR_AE;
                        sr = H10_STEP_ADDR_ERR;
                        break;
                    }
                    uint64_t a = ((uint64_t)cpu->ac << 16) | cpu->ec;
                    uint16_t hi = mem_read(cpu, ea);
                    uint16_t lo = mem_read(cpu, (uint16_t)(ea + 1u));
                    uint64_t b = ((uint64_t)hi << 16) | lo;
                    uint64_t s = a + b;
                    cpu->carry = (uint8_t)((s >> 32) & 1u);
                    cpu->ac = (uint16_t)((s >> 16) & 0xFFFFu);
                    cpu->ec = (uint16_t)(s & 0xFFFFu);
                    break;
                }
                case H10_OP_SD: {
                    if (!calc_ea(cpu, inst_pc, ir, &ea)) { sr = H10_STEP_ADDR_ERR; break; }
                    if ((uint32_t)ea + 1u >= limit) {
                        cpu->panel.mar = (uint16_t)(ea + 1u);
                        cpu->err_flags |= H10_ERR_AE;
                        sr = H10_STEP_ADDR_ERR;
                        break;
                    }
                    uint64_t a = ((uint64_t)cpu->ac << 16) | cpu->ec;
                    uint16_t hi = mem_read(cpu, ea);
                    uint16_t lo = mem_read(cpu, (uint16_t)(ea + 1u));
                    uint64_t b = ((uint64_t)hi << 16) | lo;
                    uint64_t r = a + ((~b) & 0xFFFFFFFFULL) + 1ULL;
                    cpu->carry = (uint8_t)((r >> 32) & 1u);
                    cpu->ac = (uint16_t)((r >> 16) & 0xFFFFu);
                    cpu->ec = (uint16_t)(r & 0xFFFFu);
                    break;
                }
                case H10_OP_M: {
                    if (!calc_ea(cpu, inst_pc, ir, &ea)) { sr = H10_STEP_ADDR_ERR; break; }
                    int32_t prod = (int32_t)(int16_t)cpu->ec * (int32_t)(int16_t)mem_read(cpu, ea);
                    uint32_t u = (uint32_t)prod;
                    cpu->ac = (uint16_t)(u >> 16);
                    cpu->ec = (uint16_t)(u & 0xFFFFu);
                    cpu->carry = 0;
                    break;
                }
                case H10_OP_D: {
                    if (!calc_ea(cpu, inst_pc, ir, &ea)) { sr = H10_STEP_ADDR_ERR; break; }
                    int32_t divisor = (int32_t)(int16_t)mem_read(cpu, ea);
                    if (divisor == 0) { cpu->carry = 1u; break; }
                    int32_t dividend = (int32_t)(((uint32_t)cpu->ac << 16) | (uint32_t)cpu->ec);
                    if (dividend == INT32_MIN && divisor == -1) { cpu->carry = 1u; break; }
                    int32_t q = dividend / divisor;
                    int32_t r = dividend % divisor;
                    if (q < -32768 || q > 32767) { cpu->carry = 1u; break; }
                    cpu->ec = (uint16_t)(int16_t)q;
                    cpu->ac = (uint16_t)(int16_t)r;
                    cpu->carry = 0;
                    break;
                }
                case H10_OP_SRDL:
                case H10_OP_SLDL:
                case H10_OP_SRDA:
                case H10_OP_SLDA: {
                    if ((ir & 0x07F0u) != 0) {
                        cpu->err_flags |= H10_ERR_OE;
                        sr = H10_STEP_OPCODE_ERR;
                        break;
                    }
                    unsigned n = ir & 0x0Fu;
                    if (n == 0) n = 16u;
                    uint32_t v = ((uint32_t)cpu->ac << 16) | cpu->ec;
                    if (op == H10_OP_SRDL) {
                        v >>= n;
                    } else if (op == H10_OP_SLDL) {
                        v <<= n;
                    } else if (op == H10_OP_SRDA) {
                        v = (uint32_t)((int32_t)v >> n);
                        cpu->carry = 0;
                    } else {
                        uint8_t ovf = 0;
                        for (unsigned i = 0; i < n; ++i) {
                            if (((v >> 31) ^ (v >> 30)) & 1u) ovf = 1u;
                            v = (v & 0x80000000u) | ((v << 1) & 0x7FFFFFFFu);
                        }
                        cpu->carry = ovf;
                    }
                    cpu->ac = (uint16_t)(v >> 16);
                    cpu->ec = (uint16_t)(v & 0xFFFFu);
                    break;
                }
                default:
                    cpu->err_flags |= H10_ERR_OE;
                    sr = H10_STEP_OPCODE_ERR;
                    break;
            }
            break;

        default:
            cpu->err_flags |= H10_ERR_OE;
            sr = H10_STEP_OPCODE_ERR;
            break;
    }

    if (sr != H10_STEP_OK) {
        cpu->panel.running = false;
    }
    telemetry_sample(cpu, is_io);
    return sr;
}
