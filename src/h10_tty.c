#include "h10_tty.h"
#include "h10_hal.h"

#include <stdlib.h>
#include <string.h>

void h10_tty_config_default(h10_tty_config_t *cfg) {
    if (!cfg) return;
    memset(cfg, 0, sizeof(*cfg));
    cfg->eof_char = -1;
}

static void tty_emit_raw(h10_tty_dev_t *dev, uint8_t b) {
    if (dev->cfg.out_file) {
        if (dev->out_len >= dev->out_cap) {
            size_t ncap = (dev->out_cap == 0) ? 1024u : dev->out_cap * 2u;
            uint8_t *nb = (uint8_t *)realloc(dev->out_buf, ncap);
            if (!nb) return;
            dev->out_buf = nb;
            dev->out_cap = ncap;
        }
        dev->out_buf[dev->out_len++] = b;
    } else {
        char ch = (char)b;
        h10_out(&ch, 1u);
    }
}

static void tty_tx_cb(void *ctx, uint8_t b) {
    h10_tty_dev_t *dev = (h10_tty_dev_t *)ctx;
    if (!dev) return;

    if (dev->cfg.mask_7bit) {
        b &= 0x7Fu;
    }

    if (dev->cfg.cr_mode) {
        if (b == '\r') {
            dev->tx_prev_cr = true;
            tty_emit_raw(dev, '\n');
            return;
        }
        if (b == '\n' && dev->tx_prev_cr) {
            /* Collapse CR+LF into a single LF */
            dev->tx_prev_cr = false;
            return;
        }
        dev->tx_prev_cr = false;
    }

    tty_emit_raw(dev, b);
}

static int tty_rx_raw(h10_tty_dev_t *dev) {
    if (dev->cfg.in_file) {
        if (dev->in_pos < dev->in_len) {
            return (int)dev->in_buf[dev->in_pos++];
        }
        return H10_TTY_RX_EOF;
    }
    int c = h10_stdin_read_byte();
    if (c == H10_STDIN_EOF)   return H10_TTY_RX_EOF;
    if (c == H10_STDIN_EMPTY) return H10_TTY_RX_EMPTY;
    return c;
}

static int tty_rx_cb(void *ctx) {
    h10_tty_dev_t *dev = (h10_tty_dev_t *)ctx;
    if (!dev) return H10_TTY_RX_EMPTY;

    for (;;) {
        if (dev->eof_reached) {
            if (dev->cfg.eof_char >= 0 && !dev->eof_char_sent) {
                dev->eof_char_sent = true;
                return dev->cfg.eof_char & 0xFF;
            }
            return H10_TTY_RX_EOF;
        }

        int c = tty_rx_raw(dev);
        if (c == H10_TTY_RX_EMPTY) {
            return H10_TTY_RX_EMPTY;
        }
        if (c == H10_TTY_RX_EOF) {
            dev->eof_reached = true;
            if (dev->cfg.eof_char >= 0 && !dev->eof_char_sent) {
                dev->eof_char_sent = true;
                return dev->cfg.eof_char & 0xFF;
            }
            return H10_TTY_RX_EOF;
        }

        uint8_t b = (uint8_t)(c & 0xFF);
        if (dev->cfg.mask_7bit) {
            b &= 0x7Fu;
        }

        if (dev->cfg.cr_mode) {
            if (b == '\r') {
                dev->rx_prev_cr = true;
            } else if (b == '\n') {
                if (dev->rx_prev_cr) {
                    /* Collapse CR+LF input into a single CR */
                    dev->rx_prev_cr = false;
                    continue;
                }
                b = '\r';
            } else {
                dev->rx_prev_cr = false;
            }
        }

        if (dev->cfg.local_echo) {
            tty_tx_cb(dev, b);
        }
        return (int)b;
    }
}

int h10_tty_open(h10_tty_dev_t *dev, const h10_tty_config_t *cfg) {
    if (!dev || !cfg) return -1;
    memset(dev, 0, sizeof(*dev));
    dev->cfg = *cfg;

    if (cfg->in_file) {
        if (h10_read_file(cfg->in_file, &dev->in_buf, &dev->in_len) != 0) {
            return -1;
        }
        dev->in_pos = 0;
    }
    return 0;
}

void h10_tty_attach(h10_tty_dev_t *dev, h10_cpu_t *cpu) {
    if (!dev || !cpu) return;
    h10_tty_port_t port;
    port.rx_poll = tty_rx_cb;
    port.tx_byte = tty_tx_cb;
    port.ctx     = dev;
    h10_cpu_set_tty(cpu, &port, dev->cfg.eof_halt);
}

void h10_tty_enter_run(h10_tty_dev_t *dev) {
    if (!dev) return;
    if (!dev->cfg.in_file && h10_stdin_is_tty() && !dev->raw_active) {
        h10_tty_raw_begin();
        dev->raw_active = true;
    }
}

void h10_tty_leave_run(h10_tty_dev_t *dev) {
    if (!dev) return;
    if (dev->raw_active) {
        h10_tty_raw_end();
        dev->raw_active = false;
    }
}

int h10_tty_close(h10_tty_dev_t *dev) {
    if (!dev) return 0;
    int rc = 0;
    h10_tty_leave_run(dev);

    if (dev->cfg.out_file) {
        const uint8_t *ptr = dev->out_buf ? dev->out_buf : (const uint8_t *)"";
        if (h10_write_file(dev->cfg.out_file, ptr, dev->out_len) != 0) {
            rc = -1;
        }
    }
    if (dev->in_buf) {
        free(dev->in_buf);
        dev->in_buf = NULL;
    }
    if (dev->out_buf) {
        free(dev->out_buf);
        dev->out_buf = NULL;
    }
    dev->in_len = dev->in_pos = 0;
    dev->out_len = dev->out_cap = 0;
    return rc;
}
