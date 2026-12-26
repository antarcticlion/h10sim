#include "hitac10.h"
#include "h10_console.h"
#include "h10_disasm.h"
#include "h10_hal.h"
#include "h10_panel.h"
#include "h10_tty.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *rx;
    size_t      rx_pos;
    size_t      rx_len;
    char        tx[64];
    size_t      tx_len;
} mock_tty_t;

static int mock_tty_rx(void *ctx) {
    mock_tty_t *m = (mock_tty_t *)ctx;
    if (m->rx_pos < m->rx_len) return (unsigned char)m->rx[m->rx_pos++];
    return H10_TTY_RX_EOF;
}

static void mock_tty_tx(void *ctx, uint8_t b) {
    mock_tty_t *m = (mock_tty_t *)ctx;
    if (m->tx_len + 1 < sizeof(m->tx)) {
        m->tx[m->tx_len++] = (char)b;
        m->tx[m->tx_len] = '\0';
    }
}

static void test_basic_alu_and_skips(void) {
    h10_cpu_t *cpu = (h10_cpu_t *)calloc(1, sizeof(h10_cpu_t));
    assert(cpu != NULL);
    h10_cpu_init(cpu, true);
    assert(cpu->mem_words == 32768u);

    cpu->mem[0x0010] = 0x7FFFu;
    cpu->mem[0x0011] = 0x0001u;
    cpu->mem[0x0012] = 0x0000u;

    cpu->mem[0x0200] = (H10_OP_L << 11) | 0x0010u;
    cpu->mem[0x0201] = (H10_OP_A << 11) | 0x0011u;
    cpu->mem[0x0202] = 0x6844u;
    cpu->mem[0x0203] = 0x6F00u;
    cpu->mem[0x0204] = (H10_OP_A << 11) | 0x0010u;
    cpu->mem[0x0205] = (H10_OP_A << 11) | 0x0011u;
    cpu->mem[0x0206] = 0x6841u;
    cpu->mem[0x0207] = 0x6F00u;
    cpu->mem[0x0208] = 0x6900u;
    cpu->mem[0x0209] = (H10_OP_SLL << 11) | 4u;
    cpu->mem[0x020A] = (H10_OP_ST << 11) | 0x0012u;
    cpu->mem[0x020B] = 0x6F00u;

    h10_cpu_reset(cpu, 0x0200u);
    h10_step_result_t sr = H10_STEP_OK;
    for (int i = 0; i < 32 && sr == H10_STEP_OK; ++i) sr = h10_cpu_step(cpu);
    assert(sr == H10_STEP_HALT);
    assert(cpu->pc == 0x020Cu && cpu->ac == 16u && cpu->mem[0x0012] == 16u && cpu->carry == 1u);
    free(cpu);
}

static void test_all_8_memory_variations_and_telemetry(void) {
    h10_cpu_t *cpu = (h10_cpu_t *)calloc(1, sizeof(h10_cpu_t));
    assert(cpu != NULL);
    h10_cpu_init(cpu, true);

    const uint32_t kws[8] = {4u, 8u, 12u, 16u, 20u, 24u, 28u, 32u};
    assert(!h10_mem_kw_valid(0u) && !h10_mem_kw_valid(6u) && !h10_mem_kw_valid(36u));

    for (int i = 0; i < 8; ++i) {
        uint32_t kw = kws[i];
        assert(h10_mem_kw_valid(kw));
        h10_cpu_set_mem_words(cpu, kw * 1024u);
        assert(cpu->mem_words == kw * 1024u);

        uint16_t top = (uint16_t)(kw * 1024u - 1u);
        assert((top & h10_mem_active_addr_mask(cpu->mem_words)) == top);

        assert(h10_cpu_panel_set_mar(cpu, top));
        assert(h10_cpu_panel_deposit(cpu, (uint16_t)(0xB000u + kw)));
        assert(cpu->panel.last_mem_write && cpu->panel.mar == 0x0000u);

        assert(h10_cpu_panel_set_mar(cpu, top));
        uint16_t val = 0;
        assert(h10_cpu_panel_examine(cpu, &val));
        assert(val == (uint16_t)(0xB000u + kw));

        cpu->mem[0x0010] = top;
        cpu->mem[0x0200] = (H10_OP_L << 11) | 0x0400u | 0x0010u;
        h10_cpu_reset(cpu, 0x0200u);
        assert(h10_cpu_step(cpu) == H10_STEP_OK);
        assert(cpu->ac == (uint16_t)(0xB000u + kw));
        assert(cpu->panel.last_pc == 0x0200u && cpu->panel.mar == top && cpu->panel.mdr == cpu->ac);
        assert(cpu->panel.sample_count == 1u);

        if (kw < 32u) {
            uint16_t oob = (uint16_t)(kw * 1024u);
            assert(!h10_cpu_panel_set_mar(cpu, oob));
            assert((cpu->err_flags & H10_ERR_AE) != 0);
            h10_cpu_panel_clear_err(cpu);
            assert(cpu->err_flags == 0);

            cpu->mem[0x0011] = oob;
            cpu->mem[0x0201] = (H10_OP_L << 11) | 0x0400u | 0x0011u;
            h10_cpu_panel_set_pc(cpu, 0x0201u);
            assert(h10_cpu_step(cpu) == H10_STEP_ADDR_ERR);
            assert((cpu->err_flags & H10_ERR_AE) != 0);
        }
    }

    h10_cpu_set_mem_words(cpu, 32u * 1024u);
    h10_cpu_set_ext_enabled(cpu, false);
    cpu->mem[0x0200] = (H10_OP_M << 11) | 0x0010u;
    h10_cpu_reset(cpu, 0x0200u);
    assert(h10_cpu_step(cpu) == H10_STEP_OPCODE_ERR);
    assert((cpu->err_flags & H10_ERR_OE) != 0);

    free(cpu);
}

static void test_tty_port_console_and_panel(void) {
    h10_cpu_t *cpu = (h10_cpu_t *)calloc(1, sizeof(h10_cpu_t));
    h10_console_t *con = (h10_console_t *)calloc(1, sizeof(h10_console_t));
    h10_panel_t *panel = (h10_panel_t *)calloc(1, sizeof(h10_panel_t));
    assert(cpu && con && panel);

    h10_cpu_init(cpu, true);
    h10_console_init(con);
    h10_console_attach(con, cpu);
    h10_panel_init(panel);

    cpu->mem[0x0200] = 0x7062u;
    cpu->mem[0x0201] = 0x7061u;
    cpu->mem[0x0202] = (H10_OP_B << 11) | 0x0200u | 0x0001u;
    cpu->mem[0x0203] = 0x7074u;
    cpu->mem[0x0204] = (H10_OP_ST << 11) | 0x0200u | 0x0020u;
    cpu->mem[0x0205] = (H10_OP_S << 11) | 0x0200u | 0x0021u;
    cpu->mem[0x0206] = 0x6862u;
    cpu->mem[0x0207] = 0x6F00u;
    cpu->mem[0x0208] = (H10_OP_L << 11) | 0x0200u | 0x0020u;
    cpu->mem[0x0209] = 0x7084u;
    cpu->mem[0x020A] = (H10_OP_B << 11) | 0x0200u | 0x0000u;
    cpu->mem[0x0221] = 0x0004u;

    h10_cpu_reset(cpu, 0x0200u);
    h10_console_push_str(con, "OK10\n\x04");
    for (int i = 0; i < 200; ++i) {
        if (h10_cpu_step(cpu) != H10_STEP_OK) break;
    }
    assert(cpu->halted);
    assert(strncmp(con->cells[0], "OK10", 4) == 0);

    h10_panel_action_t a = h10_panel_on_click(panel, cpu, 80, 10);
    assert(a.type == H10_ACT_NONE && panel->open_menu == 1);
    a = h10_panel_on_click(panel, cpu, 80, 22 + 3 + 2 * 20 + 5);
    assert(a.type == H10_ACT_SET_MEM_KW && a.param == 12);
    assert(panel->open_menu == -1);

    h10_panel_on_click(panel, cpu, 536, 320);
    assert((cpu->dsw & 1u) == 1u);

    a = h10_panel_on_click(panel, cpu, 40, 400);
    assert(a.type == H10_ACT_RUN);

    h10_panel_update_lamps(panel, cpu);
    h10_panel_render(panel, cpu, con);
    h10_console_render(con, true);

    mock_tty_t mock = {"XY", 0, 2, {0}, 0};
    h10_tty_port_t port = {mock_tty_rx, mock_tty_tx, &mock};
    h10_cpu_set_tty(cpu, &port, true);
    cpu->mem[0x0200] = 0x7062u;
    cpu->mem[0x0201] = 0x7061u;
    cpu->mem[0x0202] = (H10_OP_B << 11) | 0x0200u | 0x0001u;
    cpu->mem[0x0203] = 0x7076u;
    cpu->mem[0x0204] = 0x7084u;
    cpu->mem[0x0205] = (H10_OP_B << 11) | 0x0200u | 0x0001u;
    h10_cpu_reset(cpu, 0x0200u);
    h10_step_result_t sr = H10_STEP_OK;
    for (int i = 0; i < 64 && sr == H10_STEP_OK; ++i) sr = h10_cpu_step(cpu);
    assert(sr == H10_STEP_TTY_EOF && strcmp(mock.tx, "XY") == 0);

    free(panel);
    free(con);
    free(cpu);
}

int main(void) {
    h10_hal_init(NULL);
    test_basic_alu_and_skips();
    test_all_8_memory_variations_and_telemetry();
    test_tty_port_console_and_panel();
    printf("All HITAC 10 (32KW + 8 Memory Variations + Panel + Console) unit tests PASSED.\n");
    return 0;
}
