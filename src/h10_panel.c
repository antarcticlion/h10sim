#include "h10_panel.h"
#include "h10_disasm.h"
#include "h10_font8x8.h"

#include <stdio.h>
#include <string.h>

static inline uint32_t rgb(uint8_t r, uint8_t g, uint8_t b) {
    return 0xFF000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static inline uint32_t blend_pix(uint32_t dst, uint32_t src, uint8_t alpha) {
    uint32_t inv = 255u - alpha;
    uint32_t dr = (dst >> 16) & 0xFFu, dg = (dst >> 8) & 0xFFu, db = dst & 0xFFu;
    uint32_t sr = (src >> 16) & 0xFFu, sg = (src >> 8) & 0xFFu, sb = src & 0xFFu;
    uint32_t r = (sr * alpha + dr * inv) / 255u;
    uint32_t g = (sg * alpha + dg * inv) / 255u;
    uint32_t b = (sb * alpha + db * inv) / 255u;
    return 0xFF000000u | (r << 16) | (g << 8) | b;
}

static void fill_rect(uint32_t *fb, int x, int y, int w, int h, uint32_t c) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > H10_PANEL_WIDTH)  w = H10_PANEL_WIDTH - x;
    if (y + h > H10_PANEL_HEIGHT) h = H10_PANEL_HEIGHT - y;
    if (w <= 0 || h <= 0) return;
    for (int r = 0; r < h; ++r) {
        uint32_t *dst = fb + (size_t)(y + r) * H10_PANEL_WIDTH + x;
        for (int i = 0; i < w; ++i) dst[i] = c;
    }
}

static void stroke_rect(uint32_t *fb, int x, int y, int w, int h, uint32_t c) {
    fill_rect(fb, x, y, w, 1, c);
    fill_rect(fb, x, y + h - 1, w, 1, c);
    fill_rect(fb, x, y, 1, h, c);
    fill_rect(fb, x + w - 1, y, 1, h, c);
}

static void bevel_rect(uint32_t *fb, int x, int y, int w, int h,
                       uint32_t fill, uint32_t hi, uint32_t lo) {
    fill_rect(fb, x, y, w, h, fill);
    fill_rect(fb, x, y, w, 1, hi);
    fill_rect(fb, x, y, 1, h, hi);
    fill_rect(fb, x, y + h - 1, w, 1, lo);
    fill_rect(fb, x + w - 1, y, 1, h, lo);
}

static void draw_char(uint32_t *fb, int x, int y, char ch, uint32_t fg) {
    unsigned char uc = (unsigned char)ch;
    if (uc < 0x20u || uc > 0x7Eu) return;
    const uint8_t *g = h10_font8x8[uc - 0x20u];
    for (int r = 0; r < 8; ++r) {
        int py = y + r;
        if (py < 0 || py >= H10_PANEL_HEIGHT) continue;
        uint8_t bits = g[r];
        for (int c = 0; c < 8; ++c) {
            if (bits & (0x80u >> c)) {
                int px = x + c;
                if (px >= 0 && px < H10_PANEL_WIDTH) {
                    fb[(size_t)py * H10_PANEL_WIDTH + px] = fg;
                }
            }
        }
    }
}

static void draw_str(uint32_t *fb, int x, int y, const char *s, uint32_t fg) {
    while (*s) {
        draw_char(fb, x, y, *s++, fg);
        x += 8;
    }
}

static void draw_str_bold(uint32_t *fb, int x, int y, const char *s, uint32_t fg) {
    draw_str(fb, x, y, s, fg);
    draw_str(fb, x + 1, y, s, fg);
}

static void draw_bulb(uint32_t *fb, int cx, int cy, int rad,
                      float intensity, uint32_t off_col, uint32_t on_col,
                      bool disabled) {
    if (intensity < 0.0f) intensity = 0.0f;
    if (intensity > 1.0f) intensity = 1.0f;

    int halo_r = rad + 5;
    int y0 = cy - halo_r, y1 = cy + halo_r;
    int x0 = cx - halo_r, x1 = cx + halo_r;
    if (y0 < 0) y0 = 0;
    if (y1 >= H10_PANEL_HEIGHT) y1 = H10_PANEL_HEIGHT - 1;
    if (x0 < 0) x0 = 0;
    if (x1 >= H10_PANEL_WIDTH) x1 = H10_PANEL_WIDTH - 1;

    uint8_t on_r = (uint8_t)((on_col >> 16) & 0xFFu);
    uint8_t on_g = (uint8_t)((on_col >> 8) & 0xFFu);
    uint8_t on_b = (uint8_t)(on_col & 0xFFu);
    uint8_t off_r = (uint8_t)((off_col >> 16) & 0xFFu);
    uint8_t off_g = (uint8_t)((off_col >> 8) & 0xFFu);
    uint8_t off_b = (uint8_t)(off_col & 0xFFu);

    int r_bezel_sq = (rad + 2) * (rad + 2);
    int r_glass_sq = rad * rad;
    int r_halo_sq  = halo_r * halo_r;

    for (int py = y0; py <= y1; ++py) {
        int dy = py - cy;
        uint32_t *row = fb + (size_t)py * H10_PANEL_WIDTH;
        for (int px = x0; px <= x1; ++px) {
            int dx = px - cx;
            int d2 = dx * dx + dy * dy;
            if (d2 > r_halo_sq) continue;

            if (d2 <= r_glass_sq) {
                if (disabled) {
                    uint32_t c = ((dx + dy) & 2) ? rgb(30, 34, 40) : rgb(22, 25, 30);
                    row[px] = c;
                } else {
                    float t = intensity;
                    int hdx = dx + rad / 3;
                    int hdy = dy + rad / 3;
                    float spot = 1.0f - (float)(hdx * hdx + hdy * hdy) / (float)(r_glass_sq * 2 + 1);
                    if (spot < 0.0f) spot = 0.0f;

                    float r_f = (float)off_r + ((float)on_r - (float)off_r) * t + 75.0f * t * spot;
                    float g_f = (float)off_g + ((float)on_g - (float)off_g) * t + 65.0f * t * spot;
                    float b_f = (float)off_b + ((float)on_b - (float)off_b) * t + 45.0f * t * spot;
                    if (t < 0.05f && spot > 0.72f) {
                        r_f += 26.0f; g_f += 26.0f; b_f += 28.0f;
                    }
                    if (r_f > 255.0f) r_f = 255.0f;
                    if (g_f > 255.0f) g_f = 255.0f;
                    if (b_f > 255.0f) b_f = 255.0f;
                    row[px] = rgb((uint8_t)r_f, (uint8_t)g_f, (uint8_t)b_f);
                }
            } else if (d2 <= r_bezel_sq) {
                uint32_t bezel = (dy < 0) ? rgb(96, 104, 114) : rgb(34, 38, 44);
                row[px] = bezel;
                if (!disabled && intensity > 0.08f) {
                    row[px] = blend_pix(row[px], on_col, (uint8_t)(intensity * 64.0f));
                }
            } else if (!disabled && intensity > 0.08f) {
                float falloff = 1.0f - (float)(d2 - r_bezel_sq) / (float)(r_halo_sq - r_bezel_sq + 1);
                if (falloff > 0.0f) {
                    uint8_t a = (uint8_t)(intensity * falloff * falloff * 115.0f);
                    row[px] = blend_pix(row[px], on_col, a);
                }
            }
        }
    }
}

#define MENU_H        22
#define STATUS_Y      458
#define STATUS_H      22

static int bit_col_x(int bit_idx) {
    int pos = 15 - bit_idx;
    int nib = pos / 4;
    return 116 + pos * 26 + nib * 10;
}

typedef struct {
    const char *title;
    int         x;
    int         w;
} menu_hdr_t;

static const menu_hdr_t g_menus[4] = {
    {"File",    6,   48},
    {"Memory",  58,  64},
    {"CPU",     126, 44},
    {"Console", 174, 72}
};

typedef struct {
    const char             *label;
    h10_panel_action_type_t act;
    int                     param;
} menu_item_t;

static const menu_item_t g_menu_file[] = {
    {"Load hello.bin",    H10_ACT_LOAD_SAMPLE, 0},
    {"Load echo.bin",     H10_ACT_LOAD_SAMPLE, 1},
    {"Load upper.bin",    H10_ACT_LOAD_SAMPLE, 2},
    {"Load sieve.bin",    H10_ACT_LOAD_SAMPLE, 3},
    {"Load ext_math.bin", H10_ACT_LOAD_SAMPLE, 4},
    {"Load mandel16.bin", H10_ACT_LOAD_SAMPLE, 5},
    {"Load tinybasic.bin",H10_ACT_LOAD_SAMPLE, 6},
    {"Reload Current",    H10_ACT_RELOAD_FILE, 0},
    {"Clear Core Memory", H10_ACT_CLEAR_MEM,   0},
    {"Quit (Esc)",        H10_ACT_QUIT,        0}
};

static const menu_item_t g_menu_mem[] = {
    {" 4 KW ( 8 KB)", H10_ACT_SET_MEM_KW, 4},
    {" 8 KW (16 KB)", H10_ACT_SET_MEM_KW, 8},
    {"12 KW (24 KB)", H10_ACT_SET_MEM_KW, 12},
    {"16 KW (32 KB)", H10_ACT_SET_MEM_KW, 16},
    {"20 KW (40 KB)", H10_ACT_SET_MEM_KW, 20},
    {"24 KW (48 KB)", H10_ACT_SET_MEM_KW, 24},
    {"28 KW (56 KB)", H10_ACT_SET_MEM_KW, 28},
    {"32 KW (64 KB)", H10_ACT_SET_MEM_KW, 32}
};

static const menu_item_t g_menu_cpu[] = {
    {"Basic (16 inst)",      H10_ACT_SET_EXT,   0},
    {"Extended (+12 EC)",    H10_ACT_SET_EXT,   1},
    {"Speed: Slow (20 Hz)",  H10_ACT_SET_SPEED, H10_SPEED_SLOW},
    {"Speed: Med (2 kHz)",   H10_ACT_SET_SPEED, H10_SPEED_MED},
    {"Speed: Real (1.4us)",  H10_ACT_SET_SPEED, H10_SPEED_REAL},
    {"Speed: Max",           H10_ACT_SET_SPEED, H10_SPEED_MAX}
};

static const menu_item_t g_menu_con[] = {
    {"Toggle TTY Window", H10_ACT_TOGGLE_CONSOLE,  0},
    {"Theme: Amber CRT",  H10_ACT_SET_CON_THEME,   H10_CON_THEME_AMBER},
    {"Theme: Green CRT",  H10_ACT_SET_CON_THEME,   H10_CON_THEME_GREEN},
    {"Theme: ASR-33",     H10_ACT_SET_CON_THEME,   H10_CON_THEME_PAPER},
    {"Toggle CR Mode",    H10_ACT_TOGGLE_TTY_CR,   0},
    {"Toggle 7-bit Mask", H10_ACT_TOGGLE_TTY_7BIT, 0},
    {"Toggle Local Echo", H10_ACT_TOGGLE_TTY_ECHO, 0},
    {"Send Text File...", H10_ACT_SEND_TTY_FILE,   0},
    {"Send mandel.bas",   H10_ACT_SEND_SAMPLE_BAS, 0},
    {"Clear Console",     H10_ACT_CLEAR_CONSOLE,   0}
};

static void get_menu_items(int menu_idx, const menu_item_t **items, int *count, int *w) {
    switch (menu_idx) {
        case 0: *items = g_menu_file; *count = (int)(sizeof(g_menu_file)/sizeof(g_menu_file[0])); *w = 188; break;
        case 1: *items = g_menu_mem;  *count = (int)(sizeof(g_menu_mem)/sizeof(g_menu_mem[0]));   *w = 152; break;
        case 2: *items = g_menu_cpu;  *count = (int)(sizeof(g_menu_cpu)/sizeof(g_menu_cpu[0]));   *w = 188; break;
        case 3: *items = g_menu_con;  *count = (int)(sizeof(g_menu_con)/sizeof(g_menu_con[0]));   *w = 188; break;
        default: *items = NULL; *count = 0; *w = 0; break;
    }
}

typedef struct {
    const char             *label;
    const char             *sub;
    int                     x, y, w, h;
    uint32_t                cap_col;
    uint32_t                txt_col;
    h10_panel_action_type_t act;
} ctrl_btn_t;

static const ctrl_btn_t g_ctrl_btns[9] = {
    {"RUN",    "F5",  18,  386, 62, 54, 0xFF227E4Cu, 0xFFF4FFF8u, H10_ACT_RUN},
    {"STOP",   "F6",  86,  386, 62, 54, 0xFFB8302Cu, 0xFFFFF4F2u, H10_ACT_STOP},
    {"STEP",   "F10", 154, 386, 62, 54, 0xFFC47A1Eu, 0xFFFFFAF0u, H10_ACT_STEP},
    {"RESET",  "F2",  222, 386, 62, 54, 0xFFA64224u, 0xFFFFF4EEu, H10_ACT_RESET},
    {"SET PC", "DSW", 300, 386, 62, 54, 0xFF2E5E96u, 0xFFF0F7FFu, H10_ACT_SET_PC},
    {"SET AD", "DSW", 368, 386, 62, 54, 0xFF2E5E96u, 0xFFF0F7FFu, H10_ACT_SET_MAR},
    {"EXAM",   "RD",  436, 386, 60, 54, 0xFFE6E2D6u, 0xFF22262Cu, H10_ACT_EXAMINE},
    {"DEPOS",  "WR",  502, 386, 60, 54, 0xFFBA7C26u, 0xFFFFFAF0u, H10_ACT_DEPOSIT},
    {"CLR ER", "ACK", 568, 386, 56, 54, 0xFFE6E2D6u, 0xFF22262Cu, H10_ACT_CLR_ERR}
};

#define DSW_Y       302
#define DSW_H       54
#define DSW_W       20
#define DSW_CLR_X   566
#define DSW_CLR_Y   324
#define DSW_CLR_W   54
#define DSW_CLR_H   24

void h10_panel_init(h10_panel_t *p) {
    if (!p) return;
    memset(p, 0, sizeof(*p));
    p->open_menu = -1;
    p->pressed_btn = -1;
    p->speed = H10_SPEED_REAL;
    p->console_visible = true;
    snprintf(p->loaded_name, sizeof(p->loaded_name), "(no program)");
}

void h10_panel_set_loaded_name(h10_panel_t *p, const char *path) {
    if (!p || !path) return;
    const char *slash = strrchr(path, '/');
    const char *bslash = strrchr(path, '\\');
    const char *name = path;
    if (slash && slash + 1 > name) name = slash + 1;
    if (bslash && bslash + 1 > name) name = bslash + 1;
    snprintf(p->loaded_name, sizeof(p->loaded_name), "%.60s", name);
}

void h10_panel_toast(h10_panel_t *p, const char *msg) {
    if (!p || !msg) return;
    snprintf(p->toast_msg, sizeof(p->toast_msg), "%.76s", msg);
    p->toast_timer = 150u;
}

static float smooth_bulb(float cur, float target) {
    float alpha = (target > cur) ? 0.65f : 0.28f;
    float v = cur + (target - cur) * alpha;
    if (v < 0.005f) v = 0.0f;
    if (v > 0.995f) v = 1.0f;
    return v;
}

void h10_panel_update_lamps(h10_panel_t *p, h10_cpu_t *cpu) {
    if (!p || !cpu) return;
    if (p->press_timer > 0) {
        p->press_timer--;
        if (p->press_timer == 0) p->pressed_btn = -1;
    }
    if (p->toast_timer > 0) p->toast_timer--;

    uint32_t sc = cpu->panel.sample_count;
    uint16_t addr_val = cpu->panel.running ? cpu->pc : cpu->panel.mar;
    uint16_t ir_val   = p->show_mdr_on_ir ? cpu->panel.mdr : cpu->panel.ir;

    for (int i = 0; i < 15; ++i) {
        float tgt = (sc > 0u) ? ((float)cpu->panel.acc_pc[i] / (float)sc)
                              : (float)((addr_val >> i) & 1u);
        p->b_addr[i] = smooth_bulb(p->b_addr[i], tgt);
    }
    for (int i = 0; i < 16; ++i) {
        float t_ac = (sc > 0u) ? ((float)cpu->panel.acc_ac[i] / (float)sc)
                               : (float)((cpu->ac >> i) & 1u);
        float t_ec = (sc > 0u) ? ((float)cpu->panel.acc_ec[i] / (float)sc)
                               : (float)((cpu->ec >> i) & 1u);
        float t_ir;
        if (sc > 0u) {
            t_ir = p->show_mdr_on_ir ? ((float)cpu->panel.acc_mdr[i] / (float)sc)
                                     : ((float)cpu->panel.acc_ir[i] / (float)sc);
        } else {
            t_ir = (float)((ir_val >> i) & 1u);
        }
        p->b_ac[i] = smooth_bulb(p->b_ac[i], t_ac);
        p->b_ec[i] = smooth_bulb(p->b_ec[i], cpu->ext_enabled ? t_ec : 0.0f);
        p->b_ir[i] = smooth_bulb(p->b_ir[i], t_ir);
    }

    p->b_run   = smooth_bulb(p->b_run,   cpu->panel.running ? 1.0f : 0.0f);
    p->b_stop  = smooth_bulb(p->b_stop,  cpu->panel.running ? 0.0f : 1.0f);
    p->b_carry = smooth_bulb(p->b_carry, (sc > 0u) ? ((float)cpu->panel.acc_carry / (float)sc)
                                                   : (float)(cpu->carry & 1u));
    p->b_ie    = smooth_bulb(p->b_ie,    cpu->int_enable ? 1.0f : 0.0f);

    p->b_err[0] = smooth_bulb(p->b_err[0], (cpu->err_flags & H10_ERR_OE) ? 1.0f : 0.0f);
    p->b_err[1] = smooth_bulb(p->b_err[1], (cpu->err_flags & H10_ERR_AE) ? 1.0f : 0.0f);
    p->b_err[2] = smooth_bulb(p->b_err[2], (cpu->err_flags & H10_ERR_ME) ? 1.0f : 0.0f);
    p->b_err[3] = smooth_bulb(p->b_err[3], (cpu->err_flags & H10_ERR_PE) ? 1.0f : 0.0f);

    p->b_io[0] = smooth_bulb(p->b_io[0], cpu->tif ? 1.0f : 0.0f);
    p->b_io[1] = smooth_bulb(p->b_io[1], cpu->tof ? 1.0f : 0.0f);
    p->b_io[2] = smooth_bulb(p->b_io[2], cpu->trf ? 1.0f : 0.0f);
    p->b_io[3] = smooth_bulb(p->b_io[3], cpu->tpf ? 1.0f : 0.0f);

    float mw_tgt = (sc > 0u) ? ((float)cpu->panel.acc_mem_wr / (float)sc)
                             : (cpu->panel.last_mem_write ? 1.0f : 0.0f);
    p->b_mem_wr = smooth_bulb(p->b_mem_wr, mw_tgt);

    h10_cpu_telemetry_reset_window(cpu);
}

void h10_panel_on_mouse_move(h10_panel_t *p, int x, int y) {
    if (!p) return;
    p->hover_x = x;
    p->hover_y = y;
}

h10_panel_action_t h10_panel_on_click(h10_panel_t *p, h10_cpu_t *cpu, int x, int y) {
    h10_panel_action_t act = {H10_ACT_NONE, 0};
    if (!p || !cpu) return act;

    if (p->open_menu >= 0) {
        const menu_item_t *items = NULL;
        int cnt = 0, mw = 0;
        get_menu_items(p->open_menu, &items, &cnt, &mw);
        int mx = g_menus[p->open_menu].x;
        int my = MENU_H;
        int mh = cnt * 20 + 6;
        if (x >= mx && x < mx + mw && y >= my && y < my + mh) {
            int idx = (y - my - 3) / 20;
            p->open_menu = -1;
            if (idx >= 0 && idx < cnt) {
                act.type  = items[idx].act;
                act.param = items[idx].param;
                return act;
            }
            return act;
        }
    }

    if (y >= 0 && y < MENU_H) {
        for (int i = 0; i < 4; ++i) {
            if (x >= g_menus[i].x && x < g_menus[i].x + g_menus[i].w) {
                p->open_menu = (p->open_menu == i) ? -1 : i;
                return act;
            }
        }
        p->open_menu = -1;
        return act;
    }

    if (p->open_menu >= 0) {
        p->open_menu = -1;
        return act;
    }

    if (x >= 16 && x < 98 && y >= 236 && y < 280) {
        p->show_mdr_on_ir = !p->show_mdr_on_ir;
        return act;
    }

    if (y >= DSW_Y && y < DSW_Y + DSW_H) {
        for (int b = 15; b >= 0; --b) {
            int cx = bit_col_x(b);
            if (x >= cx - DSW_W / 2 - 2 && x <= cx + DSW_W / 2 + 2) {
                cpu->dsw ^= (uint16_t)(1u << b);
                return act;
            }
        }
    }

    if (x >= DSW_CLR_X && x < DSW_CLR_X + DSW_CLR_W &&
        y >= DSW_CLR_Y && y < DSW_CLR_Y + DSW_CLR_H) {
        cpu->dsw = 0;
        return act;
    }

    for (int i = 0; i < 9; ++i) {
        const ctrl_btn_t *b = &g_ctrl_btns[i];
        if (x >= b->x && x < b->x + b->w && y >= b->y && y < b->y + b->h) {
            p->pressed_btn = i;
            p->press_timer = 8u;
            act.type = b->act;
            return act;
        }
    }

    return act;
}

static bool menu_item_checked(const h10_panel_t *p, const h10_cpu_t *cpu,
                              const h10_console_t *con, const menu_item_t *it) {
    switch (it->act) {
        case H10_ACT_SET_MEM_KW:      return (cpu->mem_words / 1024u) == (uint32_t)it->param;
        case H10_ACT_SET_EXT:         return (cpu->ext_enabled ? 1 : 0) == it->param;
        case H10_ACT_SET_SPEED:       return (int)p->speed == it->param;
        case H10_ACT_TOGGLE_CONSOLE:  return p->console_visible;
        case H10_ACT_SET_CON_THEME:   return con && (int)con->theme == it->param;
        case H10_ACT_TOGGLE_TTY_CR:   return con && con->cr_mode;
        case H10_ACT_TOGGLE_TTY_7BIT: return con && con->mask_7bit;
        case H10_ACT_TOGGLE_TTY_ECHO: return con && con->local_echo;
        default:                      return false;
    }
}

static void draw_screw(uint32_t *fb, int cx, int cy) {
    for (int dy = -3; dy <= 3; ++dy) {
        int py = cy + dy;
        if (py < 0 || py >= H10_PANEL_HEIGHT) continue;
        for (int dx = -3; dx <= 3; ++dx) {
            int px = cx + dx;
            if (px < 0 || px >= H10_PANEL_WIDTH) continue;
            int d2 = dx * dx + dy * dy;
            if (d2 <= 9) {
                uint32_t c = (dx + dy < 0) ? rgb(222, 226, 230) : rgb(120, 126, 134);
                if (dx == 0 || dy == 0) c = rgb(72, 76, 84);
                fb[(size_t)py * H10_PANEL_WIDTH + px] = c;
            }
        }
    }
}

static void draw_key_switch(uint32_t *fb, int cx, int cy) {
    /* Classic 1969 Hitachi cylindrical chrome POWER/LOCK key switch */
    for (int dy = -12; dy <= 12; ++dy) {
        int py = cy + dy;
        if (py < 0 || py >= H10_PANEL_HEIGHT) continue;
        for (int dx = -12; dx <= 12; ++dx) {
            int px = cx + dx;
            if (px < 0 || px >= H10_PANEL_WIDTH) continue;
            int d2 = dx * dx + dy * dy;
            if (d2 > 144) continue;
            uint32_t c;
            if (d2 > 100) {
                c = (dy < 0) ? rgb(232, 234, 238) : rgb(98, 104, 112);
            } else if (d2 > 64) {
                c = (dx + dy < 0) ? rgb(196, 200, 206) : rgb(146, 152, 160);
            } else {
                c = (dy < 0) ? rgb(172, 176, 182) : rgb(134, 138, 146);
            }
            fb[(size_t)py * H10_PANEL_WIDTH + px] = c;
        }
    }
    for (int t = -5; t <= 5; ++t) {
        int px = cx + t / 2;
        int py = cy + t;
        fill_rect(fb, px - 1, py, 3, 1, rgb(34, 38, 44));
    }
    draw_str(fb, cx - 12, cy - 21, "PWR", rgb(46, 50, 56));
    draw_str(fb, cx - 8,  cy + 14, "ON",  rgb(176, 36, 32));
}

static void draw_annunciator(uint32_t *fb, int x, int y, int w, int h,
                             const char *lbl, float val,
                             uint32_t off_c, uint32_t on_c) {
    if (val < 0.0f) val = 0.0f;
    if (val > 1.0f) val = 1.0f;
    bevel_rect(fb, x - 1, y - 1, w + 2, h + 2, rgb(28, 32, 38), rgb(138, 144, 154), rgb(14, 16, 20));
    uint8_t on_r = (uint8_t)((on_c >> 16) & 0xFFu);
    uint8_t on_g = (uint8_t)((on_c >> 8) & 0xFFu);
    uint8_t on_b = (uint8_t)(on_c & 0xFFu);
    uint8_t off_r = (uint8_t)((off_c >> 16) & 0xFFu);
    uint8_t off_g = (uint8_t)((off_c >> 8) & 0xFFu);
    uint8_t off_b = (uint8_t)(off_c & 0xFFu);

    uint8_t cr = (uint8_t)(off_r + (on_r - off_r) * val);
    uint8_t cg = (uint8_t)(off_g + (on_g - off_g) * val);
    uint8_t cb = (uint8_t)(off_b + (on_b - off_b) * val);
    uint32_t fill = rgb(cr, cg, cb);
    fill_rect(fb, x, y, w, h, fill);
    fill_rect(fb, x + 1, y + 1, w - 2, 2, blend_pix(fill, 0xFFFFFFFFu, (uint8_t)(42 + val * 64)));
    if (val > 0.15f) {
        stroke_rect(fb, x - 2, y - 2, w + 4, h + 4, blend_pix(rgb(20, 23, 28), on_c, (uint8_t)(val * 95)));
    }
    int tw = (int)strlen(lbl) * 8;
    uint32_t tc = (val > 0.55f) ? rgb(18, 20, 24) : rgb(186, 194, 204);
    draw_str(fb, x + (w - tw) / 2, y + (h - 8) / 2, lbl, tc);
}

void h10_panel_render(h10_panel_t *p, const h10_cpu_t *cpu, const h10_console_t *con) {
    if (!p || !cpu) return;
    uint32_t *fb = p->fb;

    /* 1. Outer 19-inch brushed anodized aluminum rack cabinet frame (1969 Hitachi HITAC 10) */
    fill_rect(fb, 0, MENU_H, H10_PANEL_WIDTH, STATUS_Y - MENU_H, rgb(186, 190, 194));
    for (int y = MENU_H; y < STATUS_Y; y += 2) {
        fill_rect(fb, 0, y, H10_PANEL_WIDTH, 1, rgb(178, 182, 186));
    }
    bevel_rect(fb, 0, MENU_H, 11, STATUS_Y - MENU_H,
               rgb(168, 173, 178), rgb(218, 222, 226), rgb(104, 110, 118));
    bevel_rect(fb, H10_PANEL_WIDTH - 11, MENU_H, 11, STATUS_Y - MENU_H,
               rgb(168, 173, 178), rgb(218, 222, 226), rgb(104, 110, 118));
    draw_screw(fb, 5, 52);
    draw_screw(fb, 5, 240);
    draw_screw(fb, 5, 424);
    draw_screw(fb, H10_PANEL_WIDTH - 6, 52);
    draw_screw(fb, H10_PANEL_WIDTH - 6, 240);
    draw_screw(fb, H10_PANEL_WIDTH - 6, 424);

    /* 2. Upper Half (y=26..283): Recessed smoked-charcoal acrylic display panel in bright aluminum bezel */
    bevel_rect(fb, 12, 26, H10_PANEL_WIDTH - 24, 258,
               rgb(18, 21, 26), rgb(96, 102, 110), rgb(228, 232, 236));
    stroke_rect(fb, 13, 27, H10_PANEL_WIDTH - 26, 256, rgb(48, 54, 62));

    fill_rect(fb, 14, 28, H10_PANEL_WIDTH - 28, 40, rgb(28, 32, 38));
    fill_rect(fb, 14, 67, H10_PANEL_WIDTH - 28, 2, rgb(168, 174, 184));
    fill_rect(fb, 20, 33, 6, 28, rgb(212, 42, 36));
    fill_rect(fb, 26, 33, 2, 28, rgb(164, 170, 178));
    draw_str_bold(fb, 34, 35, "HITACHI", rgb(238, 242, 248));
    draw_str_bold(fb, 102, 35, "HITAC 10", rgb(255, 204, 96));
    {
        char spec_line[44];
        snprintf(spec_line, sizeof(spec_line), "MINI-COMPUTER %2uKW %s",
                 (unsigned)(cpu->mem_words / 1024u),
                 cpu->ext_enabled ? "EXT" : "BSC");
        draw_str(fb, 34, 51, spec_line, rgb(176, 188, 202));
    }

    typedef struct { const char *lbl; float val; uint32_t on_c; uint32_t off_c; } st_lamp_t;
    st_lamp_t st_lamps[12] = {
        {"RUN", p->b_run,    rgb(72, 244, 120), rgb(24, 46, 30)},
        {"STP", p->b_stop,   rgb(248, 82, 62),  rgb(54, 24, 22)},
        {"CRY", p->b_carry,  rgb(255, 204, 76), rgb(52, 42, 22)},
        {"IE",  p->b_ie,     rgb(92, 214, 255), rgb(22, 44, 54)},
        {"OE",  p->b_err[0], rgb(255, 68, 62),  rgb(50, 22, 22)},
        {"AE",  p->b_err[1], rgb(255, 68, 62),  rgb(50, 22, 22)},
        {"ME",  p->b_err[2], rgb(255, 68, 62),  rgb(50, 22, 22)},
        {"PE",  p->b_err[3], rgb(255, 68, 62),  rgb(50, 22, 22)},
        {"TI",  p->b_io[0],  rgb(112, 238, 152),rgb(24, 42, 30)},
        {"TO",  p->b_io[1],  rgb(255, 204, 78), rgb(50, 40, 22)},
        {"TR",  p->b_io[2],  rgb(114, 210, 255),rgb(24, 38, 48)},
        {"TP",  p->b_io[3],  rgb(255, 164, 76), rgb(50, 34, 22)}
    };
    for (int i = 0; i < 12; ++i) {
        int ax = 226 + i * 33;
        draw_annunciator(fb, ax, 36, 28, 22,
                         st_lamps[i].lbl, st_lamps[i].val,
                         st_lamps[i].off_c, st_lamps[i].on_c);
    }

    draw_str(fb, 22, 73, "REGISTER", rgb(176, 184, 196));
    for (int g = 0; g < 4; ++g) {
        int x_l = bit_col_x(15 - g * 4) - 9;
        int x_r = bit_col_x(12 - g * 4) + 9;
        uint32_t brk = (g & 1) ? rgb(120, 162, 208) : rgb(194, 198, 206);
        fill_rect(fb, x_l, 83, x_r - x_l + 1, 1, brk);
        fill_rect(fb, x_l, 81, 1, 3, brk);
        fill_rect(fb, x_r, 81, 1, 3, brk);
    }
    for (int b = 15; b >= 0; --b) {
        char num[16];
        snprintf(num, sizeof(num), "%2d", b);
        draw_str(fb, bit_col_x(b) - 8, 72, num,
                 ((b / 4) & 1) ? rgb(146, 186, 226) : rgb(224, 228, 234));
    }
    draw_str(fb, 574, 73, "HEX", rgb(176, 184, 196));

    for (int g = 1; g < 4; ++g) {
        int gx = (bit_col_x(16 - g * 4) + bit_col_x(15 - g * 4)) / 2;
        fill_rect(fb, gx, 86, 1, 194, rgb(42, 48, 58));
    }

    uint16_t addr_mask = h10_mem_active_addr_mask(cpu->mem_words);
    uint32_t bulb_on_warm  = rgb(255, 206, 86);
    uint32_t bulb_off_warm = rgb(52, 42, 26);
    uint32_t bulb_on_cyan  = rgb(130, 228, 255);
    uint32_t bulb_off_cyan = rgb(24, 44, 54);

    const int row_y[4] = {86, 136, 186, 236};
    const int row_h = 44;

    /* Row 0: ADDRESS (PC / MAR) */
    bevel_rect(fb, 16, row_y[0], H10_PANEL_WIDTH - 32, row_h,
               rgb(13, 15, 19), rgb(8, 10, 13), rgb(56, 62, 72));
    draw_str_bold(fb, 24, row_y[0] + 10, "ADDRESS", rgb(232, 236, 242));
    draw_str(fb, 24, row_y[0] + 24, cpu->panel.running ? "PC" : "MAR", rgb(148, 184, 220));
    draw_bulb(fb, bit_col_x(15), row_y[0] + 19, 6, p->b_mem_wr,
              rgb(52, 22, 22), rgb(255, 92, 64), false);
    draw_str(fb, bit_col_x(15) - 4, row_y[0] + 31, "W", rgb(212, 126, 114));
    for (int b = 14; b >= 0; --b) {
        bool active = ((addr_mask >> b) & 1u) != 0;
        draw_bulb(fb, bit_col_x(b), row_y[0] + 22, 7, p->b_addr[b],
                  bulb_off_warm, bulb_on_warm, !active);
    }
    {
        char hx[16];
        snprintf(hx, sizeof(hx), "%04X", cpu->panel.running ? cpu->pc : cpu->panel.mar);
        draw_str_bold(fb, 568, row_y[0] + 10, hx, rgb(255, 212, 112));
        snprintf(hx, sizeof(hx), "P%02u", (unsigned)((cpu->pc >> 9) & 0x3Fu));
        draw_str(fb, 568, row_y[0] + 24, hx, rgb(154, 168, 184));
    }

    /* Row 1: ACCUMULATOR (AC) */
    bevel_rect(fb, 16, row_y[1], H10_PANEL_WIDTH - 32, row_h,
               rgb(13, 15, 19), rgb(8, 10, 13), rgb(56, 62, 72));
    draw_str_bold(fb, 24, row_y[1] + 10, "ACCUM", rgb(232, 236, 242));
    draw_str(fb, 24, row_y[1] + 24, "AC", rgb(246, 200, 110));
    for (int b = 15; b >= 0; --b) {
        draw_bulb(fb, bit_col_x(b), row_y[1] + 22, 7, p->b_ac[b],
                  bulb_off_warm, bulb_on_warm, false);
    }
    {
        char hx[16];
        snprintf(hx, sizeof(hx), "%04X", cpu->ac);
        draw_str_bold(fb, 568, row_y[1] + 10, hx, rgb(255, 212, 112));
        snprintf(hx, sizeof(hx), "%+d", (int)(int16_t)cpu->ac);
        draw_str(fb, 560, row_y[1] + 24, hx, rgb(154, 168, 184));
    }

    /* Row 2: EXTENDED ACCUMULATOR (EC) */
    bevel_rect(fb, 16, row_y[2], H10_PANEL_WIDTH - 32, row_h,
               rgb(13, 15, 19), rgb(8, 10, 13), rgb(56, 62, 72));
    draw_str_bold(fb, 24, row_y[2] + 10, "EXT AC",
                  cpu->ext_enabled ? rgb(232, 236, 242) : rgb(104, 112, 122));
    draw_str(fb, 24, row_y[2] + 24, cpu->ext_enabled ? "EC (OPT)" : "DISABLED",
             cpu->ext_enabled ? rgb(134, 206, 238) : rgb(128, 98, 98));
    for (int b = 15; b >= 0; --b) {
        draw_bulb(fb, bit_col_x(b), row_y[2] + 22, 7, p->b_ec[b],
                  bulb_off_cyan, bulb_on_cyan, !cpu->ext_enabled);
    }
    {
        char hx[16];
        if (cpu->ext_enabled) {
            snprintf(hx, sizeof(hx), "%04X", cpu->ec);
            draw_str_bold(fb, 568, row_y[2] + 10, hx, rgb(138, 226, 255));
            draw_str(fb, 568, row_y[2] + 24, "32b", rgb(134, 164, 186));
        } else {
            draw_str(fb, 564, row_y[2] + 18, "BASIC", rgb(116, 122, 132));
        }
    }

    /* Row 3: INSTRUCTION REGISTER / MDR */
    bevel_rect(fb, 16, row_y[3], H10_PANEL_WIDTH - 32, row_h,
               rgb(13, 15, 19), rgb(8, 10, 13), rgb(56, 62, 72));
    draw_str_bold(fb, 24, row_y[3] + 10, p->show_mdr_on_ir ? "MEM DATA" : "INST REG",
                  rgb(232, 236, 242));
    draw_str(fb, 24, row_y[3] + 24, p->show_mdr_on_ir ? "MDR [IR]" : "IR [MDR]",
             rgb(156, 188, 220));
    if (!p->show_mdr_on_ir) {
        fill_rect(fb, bit_col_x(15) - 9, row_y[3] + 5, bit_col_x(11) - bit_col_x(15) + 18, 2, rgb(120, 168, 224));
        fill_rect(fb, bit_col_x(10) - 7, row_y[3] + 5, 14, 2, rgb(230, 136, 82));
        fill_rect(fb, bit_col_x(9)  - 7, row_y[3] + 5, 14, 2, rgb(118, 206, 142));
        fill_rect(fb, bit_col_x(8)  - 9, row_y[3] + 5, bit_col_x(0) - bit_col_x(8) + 18, 2, rgb(166, 174, 186));
    }
    for (int b = 15; b >= 0; --b) {
        draw_bulb(fb, bit_col_x(b), row_y[3] + 23, 7, p->b_ir[b],
                  bulb_off_warm, bulb_on_warm, false);
    }
    {
        char hx[16];
        snprintf(hx, sizeof(hx), "%04X", p->show_mdr_on_ir ? cpu->panel.mdr : cpu->panel.ir);
        draw_str_bold(fb, 568, row_y[3] + 10, hx, rgb(255, 212, 112));
        snprintf(hx, sizeof(hx), "D:%04X", cpu->panel.mdr);
        draw_str(fb, 560, row_y[3] + 24, hx, rgb(154, 168, 184));
    }

    /* 3. Lower Half (y=285..456): Classic 1969 Hitachi warm light-gray painted steel console deck */
    bevel_rect(fb, 12, 285, H10_PANEL_WIDTH - 24, 171,
               rgb(206, 204, 196), rgb(236, 234, 228), rgb(124, 122, 116));
    for (int y = 287; y < 454; y += 3) {
        fill_rect(fb, 14, y, H10_PANEL_WIDTH - 28, 1, rgb(200, 198, 190));
    }

    bevel_rect(fb, 16, 289, H10_PANEL_WIDTH - 32, 84,
               rgb(196, 194, 186), rgb(146, 144, 138), rgb(232, 230, 224));
    draw_str_bold(fb, 22, 294, "DATA SW", rgb(30, 34, 40));
    {
        char dstr[16];
        snprintf(dstr, sizeof(dstr), "%04X", cpu->dsw);
        fill_rect(fb, 22, 307, 38, 13, rgb(26, 30, 36));
        draw_str_bold(fb, 25, 310, dstr, rgb(255, 206, 86));
    }
    draw_key_switch(fb, 46, 346);

    for (int b = 15; b >= 0; --b) {
        int cx = bit_col_x(b);
        int sx = cx - DSW_W / 2;
        bool on = ((cpu->dsw >> b) & 1u) != 0;
        bool alt_grp = ((b / 4) & 1) != 0;

        bevel_rect(fb, sx, DSW_Y, DSW_W, DSW_H,
                   rgb(28, 32, 38), rgb(16, 18, 22), rgb(166, 164, 158));

        uint32_t cap = alt_grp
            ? (on ? rgb(56, 116, 178) : rgb(42, 82, 128))
            : (on ? rgb(246, 242, 230) : rgb(212, 208, 196));
        uint32_t hi  = alt_grp ? rgb(124, 176, 228) : rgb(255, 254, 248);
        uint32_t lo  = alt_grp ? rgb(22, 46, 76)    : rgb(120, 116, 108);

        int py = on ? (DSW_Y + 3) : (DSW_Y + 25);
        fill_rect(fb, sx + 2, on ? (py + 26) : (DSW_Y + 3), DSW_W - 4, 4, rgb(14, 16, 20));
        bevel_rect(fb, sx + 2, py, DSW_W - 4, 26, cap, hi, lo);
        fill_rect(fb, sx + 4, py + 11, DSW_W - 8, 2, hi);
        fill_rect(fb, sx + 4, py + 13, DSW_W - 8, 2, lo);

        fill_rect(fb, cx - 3, DSW_Y - 8, 7, 5, rgb(42, 46, 52));
        fill_rect(fb, cx - 2, DSW_Y - 7, 5, 3, on ? rgb(255, 196, 56) : rgb(92, 94, 96));

        char bn[16];
        snprintf(bn, sizeof(bn), "%X", b);
        draw_str_bold(fb, cx - 4, DSW_Y + DSW_H + 4, bn,
                      on ? rgb(176, 36, 32) : rgb(42, 46, 54));
    }

    {
        bool hov = (p->open_menu < 0 &&
                    p->hover_x >= DSW_CLR_X && p->hover_x < DSW_CLR_X + DSW_CLR_W &&
                    p->hover_y >= DSW_CLR_Y && p->hover_y < DSW_CLR_Y + DSW_CLR_H);
        fill_rect(fb, DSW_CLR_X - 1, DSW_CLR_Y - 1, DSW_CLR_W + 2, DSW_CLR_H + 2, rgb(42, 46, 52));
        bevel_rect(fb, DSW_CLR_X, DSW_CLR_Y, DSW_CLR_W, DSW_CLR_H,
                   hov ? rgb(248, 246, 238) : rgb(228, 224, 214),
                   rgb(255, 254, 250), rgb(118, 114, 106));
        draw_str_bold(fb, DSW_CLR_X + 15, DSW_CLR_Y + 8, "CLR", rgb(32, 36, 42));
    }

    /* 4. Control Pushbutton Escutcheon Strip (y=378..450) */
    bevel_rect(fb, 14, 378, H10_PANEL_WIDTH - 28, 70,
               rgb(54, 58, 64), rgb(30, 34, 38), rgb(228, 226, 220));
    for (int i = 0; i < 9; ++i) {
        const ctrl_btn_t *b = &g_ctrl_btns[i];
        bool hov = (p->open_menu < 0 &&
                    p->hover_x >= b->x && p->hover_x < b->x + b->w &&
                    p->hover_y >= b->y && p->hover_y < b->y + b->h);
        bool prs = (p->pressed_btn == i);

        uint32_t col = b->cap_col;
        if (hov) col = blend_pix(col, 0xFFFFFFFFu, 32);
        if (prs) col = blend_pix(col, 0xFF000000u, 48);

        uint32_t hi = prs ? rgb(24, 28, 34) : blend_pix(col, 0xFFFFFFFFu, 80);
        uint32_t lo = prs ? blend_pix(col, 0xFFFFFFFFu, 36) : rgb(26, 30, 36);

        fill_rect(fb, b->x - 2, b->y - 2, b->w + 4, b->h + 4, rgb(22, 24, 28));
        bevel_rect(fb, b->x, b->y + (prs ? 2 : 0), b->w, b->h - (prs ? 2 : 0), col, hi, lo);
        fill_rect(fb, b->x + 3, b->y + (prs ? 4 : 2), b->w - 6, 2, blend_pix(col, 0xFFFFFFFFu, 64));

        int lw = (int)strlen(b->label) * 8;
        int sw = (int)strlen(b->sub) * 8;
        int yoff = prs ? 2 : 0;
        draw_str_bold(fb, b->x + (b->w - lw) / 2, b->y + 15 + yoff, b->label, b->txt_col);
        draw_str(fb, b->x + (b->w - sw) / 2, b->y + 34 + yoff, b->sub,
                 blend_pix(b->txt_col, col, 86));
    }

    /* 5. Bottom Status Bar */
    fill_rect(fb, 0, STATUS_Y, H10_PANEL_WIDTH, STATUS_H, rgb(24, 28, 34));
    fill_rect(fb, 0, STATUS_Y, H10_PANEL_WIDTH, 1, rgb(92, 100, 112));

    if (p->toast_timer > 0) {
        draw_str(fb, 8, STATUS_Y + 7, p->toast_msg, rgb(255, 220, 110));
    } else {
        char dis[48];
        uint16_t pc = cpu->pc & H10_MEM_MASK;
        uint16_t w = ((uint32_t)pc < cpu->mem_words) ? cpu->mem[pc] : 0u;
        h10_disasm_inst(pc, w, dis, sizeof(dis));

        char st[96];
        snprintf(st, sizeof(st), "%04X:%-17.17s  INST:%-8lu %4ukIPS  %.18s",
                 pc, dis,
                 (unsigned long)cpu->inst_count,
                 (unsigned)(p->measured_ips / 1000u),
                 p->loaded_name);
        draw_str(fb, 6, STATUS_Y + 7, st, rgb(206, 218, 232));
    }

    /* 6. Top Menu Bar */
    fill_rect(fb, 0, 0, H10_PANEL_WIDTH, MENU_H, rgb(26, 30, 36));
    fill_rect(fb, 0, MENU_H - 1, H10_PANEL_WIDTH, 1, rgb(92, 100, 112));

    for (int i = 0; i < 4; ++i) {
        bool open = (p->open_menu == i);
        bool hov  = (p->hover_y >= 0 && p->hover_y < MENU_H &&
                     p->hover_x >= g_menus[i].x && p->hover_x < g_menus[i].x + g_menus[i].w);
        if (open) {
            fill_rect(fb, g_menus[i].x, 2, g_menus[i].w, MENU_H - 3, rgb(46, 92, 146));
        } else if (hov) {
            fill_rect(fb, g_menus[i].x, 2, g_menus[i].w, MENU_H - 3, rgb(48, 56, 68));
        }
        draw_str(fb, g_menus[i].x + 8, 7, g_menus[i].title, rgb(232, 238, 246));
    }

    {
        const char *spd = (p->speed == H10_SPEED_SLOW) ? "SLOW"
                        : (p->speed == H10_SPEED_MED)  ? "MED"
                        : (p->speed == H10_SPEED_REAL) ? "REAL" : "MAX";
        char badge[48];
        snprintf(badge, sizeof(badge), "[%2uKW %s | %s | TTY:%s]",
                 (unsigned)(cpu->mem_words / 1024u),
                 cpu->ext_enabled ? "EXT" : "BSC",
                 spd,
                 p->console_visible ? "ON" : "OFF");
        int bw = (int)strlen(badge) * 8;
        draw_str(fb, H10_PANEL_WIDTH - bw - 8, 7, badge, rgb(186, 212, 238));
    }

    if (p->open_menu >= 0) {
        const menu_item_t *items = NULL;
        int cnt = 0, mw = 0;
        get_menu_items(p->open_menu, &items, &cnt, &mw);
        int mx = g_menus[p->open_menu].x;
        int my = MENU_H;
        int mh = cnt * 20 + 6;
        bevel_rect(fb, mx, my, mw, mh, rgb(32, 38, 46), rgb(112, 124, 140), rgb(14, 16, 20));
        stroke_rect(fb, mx, my, mw, mh, rgb(98, 118, 144));

        for (int i = 0; i < cnt; ++i) {
            int iy = my + 3 + i * 20;
            bool hov = (p->hover_x >= mx + 2 && p->hover_x < mx + mw - 2 &&
                        p->hover_y >= iy && p->hover_y < iy + 20);
            if (hov) {
                fill_rect(fb, mx + 2, iy, mw - 4, 19, rgb(46, 92, 146));
            }
            bool chk = menu_item_checked(p, cpu, con, &items[i]);
            draw_str(fb, mx + 6,  iy + 6, chk ? "*" : " ", rgb(255, 206, 84));
            draw_str(fb, mx + 18, iy + 6, items[i].label,
                     hov ? rgb(255, 255, 255) : rgb(224, 232, 240));
        }
    }
}
