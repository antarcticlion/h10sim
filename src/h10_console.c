#include "h10_console.h"
#include "h10_font8x8.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void fb_fill(uint32_t *fb, int x, int y, int w, int h, uint32_t col) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > H10_CON_WIDTH)  w = H10_CON_WIDTH - x;
    if (y + h > H10_CON_HEIGHT) h = H10_CON_HEIGHT - y;
    if (w <= 0 || h <= 0) return;
    for (int row = 0; row < h; ++row) {
        uint32_t *dst = fb + (size_t)(y + row) * H10_CON_WIDTH + x;
        for (int col_i = 0; col_i < w; ++col_i) dst[col_i] = col;
    }
}

static void fb_char_8x8(uint32_t *fb, int x, int y, char ch, uint32_t fg) {
    unsigned char uc = (unsigned char)ch;
    if (uc < 0x20u || uc > 0x7Eu) return;
    const uint8_t *g = h10_font8x8[uc - 0x20u];
    for (int r = 0; r < 8; ++r) {
        int py = y + r;
        if (py < 0 || py >= H10_CON_HEIGHT) continue;
        uint8_t bits = g[r];
        for (int c = 0; c < 8; ++c) {
            if (bits & (0x80u >> c)) {
                int px = x + c;
                if (px >= 0 && px < H10_CON_WIDTH) {
                    fb[(size_t)py * H10_CON_WIDTH + px] = fg;
                }
            }
        }
    }
}

static void fb_char_8x14(uint32_t *fb, int x, int y, char ch, uint32_t fg) {
    unsigned char uc = (unsigned char)ch;
    if (uc < 0x20u || uc > 0x7Eu) return;
    const uint8_t *g = h10_font8x8[uc - 0x20u];
    static const uint8_t row_map[14] = {0,0, 1,1, 2,2, 3,3, 4,4, 5,5, 6,7};
    for (int r = 0; r < 14; ++r) {
        int py = y + r;
        if (py < 0 || py >= H10_CON_HEIGHT) continue;
        uint8_t bits = g[row_map[r]];
        for (int c = 0; c < 8; ++c) {
            if (bits & (0x80u >> c)) {
                int px = x + c;
                if (px >= 0 && px < H10_CON_WIDTH) {
                    fb[(size_t)py * H10_CON_WIDTH + px] = fg;
                }
            }
        }
    }
}

static void fb_str_8x8(uint32_t *fb, int x, int y, const char *s, uint32_t fg) {
    while (*s) {
        fb_char_8x8(fb, x, y, *s++, fg);
        x += 8;
    }
}

static void con_scroll_up(h10_console_t *con) {
    memmove(con->cells[0], con->cells[1], (size_t)(H10_CON_ROWS - 1) * H10_CON_COLS);
    memset(con->cells[H10_CON_ROWS - 1], ' ', H10_CON_COLS);
}

static void con_newline(h10_console_t *con) {
    con->cur_x = 0;
    con->cur_y++;
    if (con->cur_y >= H10_CON_ROWS) {
        con_scroll_up(con);
        con->cur_y = H10_CON_ROWS - 1;
    }
}

void h10_console_init(h10_console_t *con) {
    if (!con) return;
    memset(con, 0, sizeof(*con));
    con->theme = H10_CON_THEME_AMBER;
    con->local_echo = true;
    h10_console_clear(con);
}

void h10_console_stop_stream(h10_console_t *con) {
    if (!con) return;
    free(con->rx_stream_buf);
    con->rx_stream_buf = NULL;
    con->rx_stream_len = 0;
    con->rx_stream_pos = 0;
}

void h10_console_free(h10_console_t *con) {
    h10_console_stop_stream(con);
}

size_t h10_console_stream_remaining(const h10_console_t *con) {
    if (!con || !con->rx_stream_buf || con->rx_stream_pos >= con->rx_stream_len) return 0;
    return con->rx_stream_len - con->rx_stream_pos;
}

bool h10_console_stream_bytes(h10_console_t *con, const uint8_t *data, size_t len) {
    if (!con || !data || len == 0) return false;
    size_t rem = h10_console_stream_remaining(con);
    uint8_t *nbuf = (uint8_t *)malloc(rem + len);
    if (!nbuf) return false;
    if (rem > 0) {
        memcpy(nbuf, con->rx_stream_buf + con->rx_stream_pos, rem);
    }
    memcpy(nbuf + rem, data, len);
    free(con->rx_stream_buf);
    con->rx_stream_buf = nbuf;
    con->rx_stream_len = rem + len;
    con->rx_stream_pos = 0;
    return true;
}

bool h10_console_stream_file(h10_console_t *con, const char *path) {
    if (!con || !path) return false;
    FILE *fp = fopen(path, "rb");
    if (!fp) return false;
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return false; }
    long fsz = ftell(fp);
    if (fsz <= 0) { fclose(fp); return false; }
    rewind(fp);
    uint8_t *buf = (uint8_t *)malloc((size_t)fsz);
    if (!buf) { fclose(fp); return false; }
    size_t got = fread(buf, 1, (size_t)fsz, fp);
    fclose(fp);
    bool ok = (got > 0) && h10_console_stream_bytes(con, buf, got);
    free(buf);
    return ok;
}

void h10_console_clear(h10_console_t *con) {
    if (!con) return;
    memset(con->cells, ' ', sizeof(con->cells));
    con->cur_x = 0;
    con->cur_y = 0;
    con->tx_prev_cr = false;
}

size_t h10_console_rx_pending(const h10_console_t *con) {
    if (!con) return 0;
    size_t q = (con->rx_head + H10_CON_RX_CAP - con->rx_tail) % H10_CON_RX_CAP;
    return q + h10_console_stream_remaining(con);
}

bool h10_console_push_rx(h10_console_t *con, uint8_t byte) {
    if (!con) return false;
    if (con->mask_7bit) byte &= 0x7Fu;
    if (con->cr_mode && byte == '\n') byte = '\r';

    size_t next = (con->rx_head + 1u) % H10_CON_RX_CAP;
    if (next == con->rx_tail) return false;
    con->rx_q[con->rx_head] = byte;
    con->rx_head = next;
    con->rx_flash = 8u;
    con->rx_total++;
    if (con->local_echo) {
        h10_console_put_tx(con, byte);
    }
    return true;
}

void h10_console_push_str(h10_console_t *con, const char *s) {
    if (!con || !s) return;
    while (*s) {
        h10_console_push_rx(con, (uint8_t)*s++);
    }
}

void h10_console_put_tx(h10_console_t *con, uint8_t byte) {
    if (!con) return;
    if (con->mask_7bit) byte &= 0x7Fu;
    con->tx_flash = 8u;
    con->tx_total++;

    if (con->mirror_tx) {
        con->mirror_tx(con->mirror_ctx, byte);
    }

    if (byte == '\a') {
        con->bel_flash = 10u;
        return;
    }
    if (byte == '\r') {
        con->tx_prev_cr = true;
        if (con->cr_mode) {
            con_newline(con);
        } else {
            con->cur_x = 0;
        }
        return;
    }
    if (byte == '\n') {
        if (con->cr_mode && con->tx_prev_cr) {
            con->tx_prev_cr = false;
            return;
        }
        con->tx_prev_cr = false;
        con_newline(con);
        return;
    }
    con->tx_prev_cr = false;

    if (byte == '\b' || byte == 0x7Fu) {
        if (con->cur_x > 0) {
            con->cur_x--;
            con->cells[con->cur_y][con->cur_x] = ' ';
        }
        return;
    }
    if (byte == '\t') {
        int spaces = 8 - (con->cur_x % 8);
        for (int i = 0; i < spaces; ++i) {
            con->cells[con->cur_y][con->cur_x++] = ' ';
            if (con->cur_x >= H10_CON_COLS) con_newline(con);
        }
        return;
    }
    if (byte >= 0x20u && byte <= 0x7Eu) {
        if (con->cur_x >= H10_CON_COLS) {
            con_newline(con);
        }
        con->cells[con->cur_y][con->cur_x++] = (char)byte;
    }
}

static int con_rx_cb(void *ctx) {
    h10_console_t *con = (h10_console_t *)ctx;
    if (!con) return H10_TTY_RX_EMPTY;
    if (con->rx_head != con->rx_tail) {
        uint8_t b = con->rx_q[con->rx_tail];
        con->rx_tail = (con->rx_tail + 1u) % H10_CON_RX_CAP;
        return (int)b;
    }
    if (con->rx_stream_buf && con->rx_stream_pos < con->rx_stream_len) {
        uint8_t b = con->rx_stream_buf[con->rx_stream_pos++];
        if (b == '\r' && con->rx_stream_pos < con->rx_stream_len &&
            con->rx_stream_buf[con->rx_stream_pos] == '\n') {
            b = con->rx_stream_buf[con->rx_stream_pos++];
        }
        if (con->mask_7bit) b &= 0x7Fu;
        if (con->cr_mode && b == '\n') b = '\r';
        con->rx_flash = 8u;
        con->rx_total++;
        if (con->local_echo) {
            h10_console_put_tx(con, b);
        }
        if (con->rx_stream_pos >= con->rx_stream_len) {
            h10_console_stop_stream(con);
        }
        return (int)b;
    }
    return H10_TTY_RX_EMPTY;
}

static void con_tx_cb(void *ctx, uint8_t b) {
    h10_console_put_tx((h10_console_t *)ctx, b);
}

void h10_console_attach(h10_console_t *con, h10_cpu_t *cpu) {
    if (!con || !cpu) return;
    h10_tty_port_t port;
    port.rx_poll = con_rx_cb;
    port.tx_byte = con_tx_cb;
    port.ctx     = con;
    h10_cpu_set_tty(cpu, &port, false);
}

void h10_console_render(h10_console_t *con, bool focused) {
    if (!con) return;
    con->frame_tick++;
    if (con->rx_flash > 0)  con->rx_flash--;
    if (con->tx_flash > 0)  con->tx_flash--;
    if (con->bel_flash > 0) con->bel_flash--;

    uint32_t bg, bg_alt, fg, cur_bg, cur_fg, bar_bg, bar_fg, border;
    bool scanline = false;

    if (con->theme == H10_CON_THEME_GREEN) {
        bg      = 0xFF07140Au;
        bg_alt  = 0xFF050F08u;
        fg      = 0xFF42F072u;
        cur_bg  = 0xFF42F072u;
        cur_fg  = 0xFF07140Au;
        bar_bg  = 0xFF102016u;
        bar_fg  = 0xFF88D89Cu;
        border  = 0xFF20442Cu;
        scanline = true;
    } else if (con->theme == H10_CON_THEME_PAPER) {
        bg      = 0xFFF4EFE0u;
        bg_alt  = 0xFFE6EBD8u;
        fg      = 0xFF22201Cu;
        cur_bg  = 0xFF444038u;
        cur_fg  = 0xFFF4EFE0u;
        bar_bg  = 0xFF36383Cu;
        bar_fg  = 0xFFE6E8ECu;
        border  = 0xFFB8B4A4u;
    } else {
        bg      = 0xFF140F07u;
        bg_alt  = 0xFF0F0B05u;
        fg      = 0xFFFFB430u;
        cur_bg  = 0xFFFFB430u;
        cur_fg  = 0xFF140F07u;
        bar_bg  = 0xFF221A10u;
        bar_fg  = 0xFFE8C078u;
        border  = 0xFF46351Eu;
        scanline = true;
    }

    uint32_t top_col = (con->bel_flash > 0) ? 0xFF883020u : bar_bg;
    fb_fill(con->fb, 0, 0, H10_CON_WIDTH, 24, top_col);
    fb_fill(con->fb, 0, 23, H10_CON_WIDTH, 1, border);
    fb_str_8x8(con->fb, 10, 8, "HITAC 10 SERIAL CONSOLE (ASR-33 TTY 80x25)", bar_fg);

    uint32_t tx_led = (con->tx_flash > 0) ? 0xFFFFAA20u : 0xFF443622u;
    uint32_t rx_led = (con->rx_flash > 0) ? 0xFF40E870u : 0xFF223E2Au;
    fb_fill(con->fb, 514, 7, 10, 10, tx_led);
    fb_str_8x8(con->fb, 528, 8, "TX", bar_fg);
    fb_fill(con->fb, 560, 7, 10, 10, rx_led);
    fb_str_8x8(con->fb, 574, 8, "RX", bar_fg);
    fb_str_8x8(con->fb, 602, 8, focused ? "KEY" : "   ", 0xFF70D8FFu);

    for (int r = 0; r < H10_CON_ROWS; ++r) {
        int ry = 24 + r * 16;
        uint32_t row_bg = (con->theme == H10_CON_THEME_PAPER && ((r / 3) & 1)) ? bg_alt : bg;
        fb_fill(con->fb, 0, ry, H10_CON_WIDTH, 16, row_bg);

        if (scanline) {
            for (int sy = 1; sy < 16; sy += 2) {
                fb_fill(con->fb, 0, ry + sy, H10_CON_WIDTH, 1, bg_alt);
            }
        }

        for (int c = 0; c < H10_CON_COLS; ++c) {
            char ch = con->cells[r][c];
            if (ch != ' ') {
                fb_char_8x14(con->fb, c * 8, ry + 1, ch, fg);
            }
        }
    }

    bool blink_on = ((con->frame_tick / 24u) & 1u) == 0u;
    if (con->cur_y >= 0 && con->cur_y < H10_CON_ROWS && con->cur_x >= 0) {
        int disp_x = (con->cur_x < H10_CON_COLS) ? con->cur_x : (H10_CON_COLS - 1);
        int cx = disp_x * 8;
        int cy = 24 + con->cur_y * 16;
        if (focused && blink_on) {
            fb_fill(con->fb, cx, cy + 1, 8, 14, cur_bg);
            char under = con->cells[con->cur_y][disp_x];
            if (under != ' ') fb_char_8x14(con->fb, cx, cy + 1, under, cur_fg);
        } else if (!focused) {
            fb_fill(con->fb, cx, cy + 13, 8, 2, cur_bg);
        }
    }

    fb_fill(con->fb, 0, 424, H10_CON_WIDTH, 24, bar_bg);
    fb_fill(con->fb, 0, 424, H10_CON_WIDTH, 1, border);

    char status[96];
    const char *tname = (con->theme == H10_CON_THEME_GREEN) ? "GREEN"
                      : (con->theme == H10_CON_THEME_PAPER) ? "PAPER" : "AMBER";
    snprintf(status, sizeof(status),
             "MODE:%s%s%s  THEME:%-5s  RXQ:%u  TX:%lu RX:%lu  [Ctrl+D=EOT]",
             con->cr_mode    ? "CR "   : "LF ",
             con->mask_7bit  ? "7B "   : "8B ",
             con->local_echo ? "ECHO"  : "NOEC",
             tname,
             (unsigned)h10_console_rx_pending(con),
             (unsigned long)con->tx_total,
             (unsigned long)con->rx_total);
    fb_str_8x8(con->fb, 10, 432, status, bar_fg);
}
