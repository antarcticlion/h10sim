#ifndef _WIN32
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#endif
#include "hitac10.h"
#include "h10_console.h"
#include "h10_disasm.h"
#include "h10_hal.h"
#include "h10_panel.h"

#include <SDL.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>
#endif

typedef struct {
    h10_cpu_t     cpu;
    h10_panel_t   panel;
    h10_console_t con;

    SDL_Window   *panel_win;
    SDL_Renderer *panel_ren;
    SDL_Texture  *panel_tex;
    Uint32        panel_win_id;

    SDL_Window   *con_win;
    SDL_Renderer *con_ren;
    SDL_Texture  *con_tex;
    Uint32        con_win_id;

    bool          quit;
    bool          con_focused;
    uint16_t      load_org;
    uint16_t      start_pc;
    bool          has_start_pc;
    bool          force_raw;
    bool          little_endian;
    char          current_path[512];
    char          base_dir[512];

    const char   *ptp_out_path;
    uint8_t      *ptr_data;
    FILE         *tty_log_fp;
} h10_sim_t;

static const char *g_sample_names[7] = {
    "hello.bin",
    "echo.bin",
    "upper.bin",
    "sieve.bin",
    "ext_math.bin",
    "mandel16.bin",
    "tinybasic.bin"
};

static const char *g_sample_bas[1] = {
    "mandel.bas"
};

static void print_usage(void) {
    printf(
        "HITAC 10 SDL2 Host Simulator (640x480 Front Panel + Separate Serial Console)\n"
        "Usage: h10sim [options] [program.bin]\n"
        "  -M <kw>           Memory size in K-words: 4,8,12,16,20,24,28,32 (default: 32)\n"
        "  --basic           Basic HITAC 10 mode (16 instructions, EC disabled)\n"
        "  -a <hex>          Raw binary load origin word address (default: 0000)\n"
        "  -s <hex>          Override start PC word address (0000..7FFF)\n"
        "  -w <hex>          Initial Data Switch value (DSW, default: 0000)\n"
        "  -t <file>         Paper Tape Reader (PTR) input file\n"
        "  -p <file>         Paper Tape Punch (PTP) output file (saved on exit)\n"
        "  --raw             Force raw 16-bit binary\n"
        "  --le              Little-endian raw binary\n"
        "  --run             Start CPU running immediately on launch\n"
        "  --speed <mode>    slow | med | real | max (default: real)\n"
        "  --theme <name>    amber | green | paper (default: amber)\n"
        "  --tty-cr          ASR-33 CR newline translation\n"
        "  --tty-7bit        Mask TTY bytes to 7-bit ASCII\n"
        "  --tty-echo        Enable local echo on console (default: ON)\n"
        "  --no-tty-echo     Disable local echo on console\n"
        "  --tty-in <file>   Stream text file into TTY IN on startup\n"
        "  --tty-out <file>  Mirror TTY OUT bytes to file\n"
        "  --scale <1|2>     Initial window scale factor (default: 1 = 640x480)\n"
        "  -h, --help        Show this help\n"
    );
}

static bool parse_hex_range(const char *s, unsigned long max_v, uint16_t *out) {
    if (!s || !*s) return false;
    char *end = NULL;
    unsigned long v = strtoul(s, &end, 16);
    if (!end || *end != '\0' || v > max_v) return false;
    *out = (uint16_t)v;
    return true;
}

static void tty_log_mirror(void *ctx, uint8_t b) {
    FILE *fp = (FILE *)ctx;
    if (fp) {
        fputc((int)b, fp);
        fflush(fp);
    }
}

static bool sim_load_program(h10_sim_t *sim, const char *path) {
    uint8_t *raw = NULL;
    size_t raw_len = 0;
    if (h10_read_file(path, &raw, &raw_len) != 0) {
        char msg[80];
        snprintf(msg, sizeof(msg), "ERROR: cannot read %.56s", path);
        h10_panel_toast(&sim->panel, msg);
        return false;
    }

    h10_bin_info_t info;
    int rc = h10_bin_load_mem(raw, raw_len, sim->cpu.mem, sim->cpu.mem_words,
                              sim->load_org, sim->force_raw, sim->little_endian, &info);
    free(raw);
    if (rc != 0) {
        char msg[80];
        snprintf(msg, sizeof(msg), "LOAD ERR (%d): check -M %uKW vs image size",
                 rc, (unsigned)(sim->cpu.mem_words / 1024u));
        h10_panel_toast(&sim->panel, msg);
        return false;
    }

    uint16_t entry = sim->has_start_pc ? sim->start_pc : info.entry;
    sim->start_pc = entry;
    h10_cpu_reset(&sim->cpu, entry);
    snprintf(sim->current_path, sizeof(sim->current_path), "%.500s", path);
    h10_panel_set_loaded_name(&sim->panel, path);
    sim->panel.show_mdr_on_ir = false;

    char msg[80];
    snprintf(msg, sizeof(msg), "LOADED %.36s (ORG=%04X ENTRY=%04X %uW)",
             sim->panel.loaded_name, info.origin, entry, (unsigned)info.word_count);
    h10_panel_toast(&sim->panel, msg);
    return true;
}

static bool sim_load_sample(h10_sim_t *sim, int idx) {
    if (idx < 0 || idx >= 7) return false;
    const char *name = g_sample_names[idx];
    char cand[640];

    snprintf(cand, sizeof(cand), "samples/%s", name);
    if (sim_load_program(sim, cand)) return true;

    snprintf(cand, sizeof(cand), "../samples/%s", name);
    if (sim_load_program(sim, cand)) return true;

    if (sim->base_dir[0] != '\0') {
        snprintf(cand, sizeof(cand), "%ssamples/%s", sim->base_dir, name);
        if (sim_load_program(sim, cand)) return true;
        snprintf(cand, sizeof(cand), "%s../samples/%s", sim->base_dir, name);
        if (sim_load_program(sim, cand)) return true;
    }

    snprintf(cand, sizeof(cand), "%s", name);
    return sim_load_program(sim, cand);
}

static bool has_text_ext(const char *path) {
    if (!path) return false;
    const char *dot = strrchr(path, '.');
    if (!dot) return false;
    char ext[16];
    size_t i = 0;
    for (const char *p = dot + 1; *p && i + 1 < sizeof(ext); ++p) {
        char c = *p;
        if (c >= 'A' && c <= 'Z') c = (char)(c + ('a' - 'A'));
        ext[i++] = c;
    }
    ext[i] = '\0';
    return (strcmp(ext, "bas") == 0 || strcmp(ext, "txt") == 0 || strcmp(ext, "asc") == 0);
}

static bool sim_send_tty_file(h10_sim_t *sim, const char *path) {
    if (!sim || !path || !*path) return false;
    if (!h10_console_stream_file(&sim->con, path)) {
        char msg[80];
        snprintf(msg, sizeof(msg), "ERROR: cannot send %.54s", path);
        h10_panel_toast(&sim->panel, msg);
        return false;
    }
    const char *base = path;
    const char *s1 = strrchr(path, '/');
    const char *s2 = strrchr(path, '\\');
    if (s1 && s1 + 1 > base) base = s1 + 1;
    if (s2 && s2 + 1 > base) base = s2 + 1;
    char msg[80];
    snprintf(msg, sizeof(msg), "TTY STREAMING %.36s (%u B)",
             base, (unsigned)h10_console_stream_remaining(&sim->con));
    h10_panel_toast(&sim->panel, msg);
    return true;
}

static bool sim_send_sample_bas(h10_sim_t *sim, int idx) {
    if (idx < 0 || idx >= 1) return false;
    const char *name = g_sample_bas[idx];
    char cand[640];
    snprintf(cand, sizeof(cand), "samples/%s", name);
    if (sim_send_tty_file(sim, cand)) return true;
    snprintf(cand, sizeof(cand), "../samples/%s", name);
    if (sim_send_tty_file(sim, cand)) return true;
    snprintf(cand, sizeof(cand), "examples/hitac10_tinybasic/bas/%s", name);
    if (sim_send_tty_file(sim, cand)) return true;
    snprintf(cand, sizeof(cand), "../examples/hitac10_tinybasic/bas/%s", name);
    if (sim_send_tty_file(sim, cand)) return true;
    if (sim->base_dir[0] != '\0') {
        snprintf(cand, sizeof(cand), "%ssamples/%s", sim->base_dir, name);
        if (sim_send_tty_file(sim, cand)) return true;
        snprintf(cand, sizeof(cand), "%s../samples/%s", sim->base_dir, name);
        if (sim_send_tty_file(sim, cand)) return true;
        snprintf(cand, sizeof(cand), "%s../../examples/hitac10_tinybasic/bas/%s", sim->base_dir, name);
        if (sim_send_tty_file(sim, cand)) return true;
    }
    snprintf(cand, sizeof(cand), "%s", name);
    return sim_send_tty_file(sim, cand);
}

static bool sim_pick_text_file(char *out, size_t cap) {
    if (!out || cap < 2) return false;
    out[0] = '\0';
#ifdef _WIN32
    OPENFILENAMEA ofn;
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.lpstrFilter = "BASIC / Text (*.bas;*.txt)\0*.bas;*.txt\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile   = out;
    ofn.nMaxFile    = (DWORD)cap;
    ofn.lpstrTitle  = "Send Text File to HITAC 10 TTY";
    ofn.Flags       = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    return GetOpenFileNameA(&ofn) != 0;
#else
    static const char *cmds[] = {
        "zenity --file-selection --title=\"Send Text File to HITAC 10 TTY\" "
        "--file-filter=\"BASIC / Text (*.bas *.txt) | *.bas *.txt\" "
        "--file-filter=\"All files | *\" 2>/dev/null",
        "kdialog --getopenfilename . \"*.bas *.txt | BASIC / Text\" 2>/dev/null"
    };
    for (size_t i = 0; i < sizeof(cmds) / sizeof(cmds[0]); ++i) {
        FILE *pp = popen(cmds[i], "r");
        if (!pp) continue;
        if (fgets(out, (int)cap, pp) != NULL) {
            size_t len = strlen(out);
            while (len > 0 && (out[len - 1] == '\n' || out[len - 1] == '\r')) {
                out[--len] = '\0';
            }
            int st = pclose(pp);
            if (st == 0 && len > 0) return true;
        } else {
            pclose(pp);
        }
        out[0] = '\0';
    }
    return false;
#endif
}

static void sim_set_console_visible(h10_sim_t *sim, bool visible) {
    sim->panel.console_visible = visible;
    if (!sim->con_win) return;
    if (visible) {
        SDL_ShowWindow(sim->con_win);
        SDL_RaiseWindow(sim->con_win);
    } else {
        SDL_HideWindow(sim->con_win);
        sim->con_focused = false;
    }
}

static void sim_update_titles(h10_sim_t *sim) {
    char title[128];
    snprintf(title, sizeof(title), "HITAC 10 Front Panel [%uKW %s] - %.60s",
             (unsigned)(sim->cpu.mem_words / 1024u),
             sim->cpu.ext_enabled ? "EXT" : "BASIC",
             sim->panel.loaded_name);
    if (sim->panel_win) SDL_SetWindowTitle(sim->panel_win, title);
}

static void sim_apply_action(h10_sim_t *sim, h10_panel_action_t act) {
    char msg[80];
    switch (act.type) {
        case H10_ACT_NONE:
            break;
        case H10_ACT_RUN:
            if (sim->cpu.halted) sim->cpu.halted = false;
            sim->cpu.panel.running = true;
            sim->panel.show_mdr_on_ir = false;
            h10_panel_toast(&sim->panel, "CPU RUNNING");
            break;
        case H10_ACT_STOP:
            sim->cpu.panel.running = false;
            h10_panel_toast(&sim->panel, "CPU STOPPED");
            break;
        case H10_ACT_STEP: {
            sim->cpu.panel.running = false;
            sim->cpu.halted = false;
            sim->panel.show_mdr_on_ir = false;
            h10_step_result_t sr = h10_cpu_step(&sim->cpu);
            if (sr == H10_STEP_HALT)            h10_panel_toast(&sim->panel, "HALTED (HLT)");
            else if (sr == H10_STEP_OPCODE_ERR) h10_panel_toast(&sim->panel, "ERROR: OPCODE ERROR (OE)");
            else if (sr == H10_STEP_ADDR_ERR)   h10_panel_toast(&sim->panel, "ERROR: ADDRESS ERROR (AE)");
            break;
        }
        case H10_ACT_RESET:
            h10_cpu_reset(&sim->cpu, sim->start_pc);
            sim->panel.show_mdr_on_ir = false;
            snprintf(msg, sizeof(msg), "RESET PC=%04X", sim->cpu.pc);
            h10_panel_toast(&sim->panel, msg);
            break;
        case H10_ACT_SET_PC:
            sim->cpu.panel.running = false;
            h10_cpu_panel_set_pc(&sim->cpu, sim->cpu.dsw);
            sim->start_pc = sim->cpu.pc;
            sim->panel.show_mdr_on_ir = false;
            snprintf(msg, sizeof(msg), "SET PC <- %04X", sim->cpu.pc);
            h10_panel_toast(&sim->panel, msg);
            break;
        case H10_ACT_SET_MAR:
            sim->cpu.panel.running = false;
            if (h10_cpu_panel_set_mar(&sim->cpu, sim->cpu.dsw)) {
                sim->panel.show_mdr_on_ir = true;
                snprintf(msg, sizeof(msg), "MAR=%04X  DATA=%04X", sim->cpu.panel.mar, sim->cpu.panel.mdr);
            } else {
                snprintf(msg, sizeof(msg), "ADDR ERR: %04X >= %uKW",
                         sim->cpu.panel.mar, (unsigned)(sim->cpu.mem_words / 1024u));
            }
            h10_panel_toast(&sim->panel, msg);
            break;
        case H10_ACT_EXAMINE: {
            sim->cpu.panel.running = false;
            uint16_t a = sim->cpu.panel.mar;
            uint16_t v = 0;
            if (h10_cpu_panel_examine(&sim->cpu, &v)) {
                sim->panel.show_mdr_on_ir = true;
                snprintf(msg, sizeof(msg), "EXAM [%04X] = %04X (NEXT MAR=%04X)",
                         a, v, sim->cpu.panel.mar);
            } else {
                snprintf(msg, sizeof(msg), "EXAM ADDR ERR at %04X", a);
            }
            h10_panel_toast(&sim->panel, msg);
            break;
        }
        case H10_ACT_DEPOSIT: {
            sim->cpu.panel.running = false;
            uint16_t a = sim->cpu.panel.mar;
            if (h10_cpu_panel_deposit(&sim->cpu, sim->cpu.dsw)) {
                sim->panel.show_mdr_on_ir = true;
                snprintf(msg, sizeof(msg), "DEPOSIT [%04X] <- %04X (NEXT MAR=%04X)",
                         a, sim->cpu.dsw, sim->cpu.panel.mar);
            } else {
                snprintf(msg, sizeof(msg), "DEPOSIT ADDR ERR at %04X", a);
            }
            h10_panel_toast(&sim->panel, msg);
            break;
        }
        case H10_ACT_CLR_ERR:
            h10_cpu_panel_clear_err(&sim->cpu);
            h10_panel_toast(&sim->panel, "ERROR FLAGS CLEARED");
            break;
        case H10_ACT_LOAD_SAMPLE:
            sim->has_start_pc = false;
            if (sim_load_sample(sim, act.param)) {
                sim_update_titles(sim);
            }
            break;
        case H10_ACT_RELOAD_FILE:
            if (sim->current_path[0] != '\0') {
                sim_load_program(sim, sim->current_path);
                sim_update_titles(sim);
            } else {
                h10_panel_toast(&sim->panel, "NO FILE LOADED (DRAG & DROP .BIN)");
            }
            break;
        case H10_ACT_CLEAR_MEM:
            sim->cpu.panel.running = false;
            memset(sim->cpu.mem, 0, sizeof(sim->cpu.mem));
            h10_cpu_reset(&sim->cpu, 0x0000u);
            h10_panel_toast(&sim->panel, "CORE MEMORY CLEARED");
            break;
        case H10_ACT_SET_MEM_KW:
            if (h10_mem_kw_valid((uint32_t)act.param)) {
                sim->cpu.panel.running = false;
                h10_cpu_set_mem_words(&sim->cpu, (uint32_t)act.param * 1024u);
                h10_cpu_panel_clear_err(&sim->cpu);
                snprintf(msg, sizeof(msg), "MEMORY CONFIGURED: %u KW (%u KB, 0000..%04X)",
                         (unsigned)act.param, (unsigned)(act.param * 2),
                         (unsigned)(act.param * 1024 - 1));
                h10_panel_toast(&sim->panel, msg);
                sim_update_titles(sim);
            }
            break;
        case H10_ACT_SET_EXT:
            h10_cpu_set_ext_enabled(&sim->cpu, act.param != 0);
            h10_panel_toast(&sim->panel, act.param ? "CPU: EXTENDED (+12 EC INST)"
                                                   : "CPU: BASIC (16 INST, NO EC)");
            sim_update_titles(sim);
            break;
        case H10_ACT_SET_SPEED:
            sim->panel.speed = (h10_speed_t)act.param;
            h10_panel_toast(&sim->panel,
                            act.param == H10_SPEED_SLOW ? "SPEED: SLOW (20 IPS)" :
                            act.param == H10_SPEED_MED  ? "SPEED: MEDIUM (2 kIPS)" :
                            act.param == H10_SPEED_REAL ? "SPEED: REAL HITAC 10 (1.4us)" :
                                                          "SPEED: MAX");
            break;
        case H10_ACT_TOGGLE_CONSOLE:
            sim_set_console_visible(sim, !sim->panel.console_visible);
            break;
        case H10_ACT_SET_CON_THEME:
            sim->con.theme = (h10_con_theme_t)act.param;
            h10_panel_toast(&sim->panel, "CONSOLE THEME UPDATED");
            break;
        case H10_ACT_TOGGLE_TTY_CR:
            sim->con.cr_mode = !sim->con.cr_mode;
            h10_panel_toast(&sim->panel, sim->con.cr_mode ? "TTY CR MODE: ON" : "TTY CR MODE: OFF");
            break;
        case H10_ACT_TOGGLE_TTY_7BIT:
            sim->con.mask_7bit = !sim->con.mask_7bit;
            h10_panel_toast(&sim->panel, sim->con.mask_7bit ? "TTY 7-BIT MASK: ON" : "TTY 7-BIT MASK: OFF");
            break;
        case H10_ACT_TOGGLE_TTY_ECHO:
            sim->con.local_echo = !sim->con.local_echo;
            h10_panel_toast(&sim->panel, sim->con.local_echo ? "TTY LOCAL ECHO: ON" : "TTY LOCAL ECHO: OFF");
            break;
        case H10_ACT_SEND_TTY_FILE: {
            char picked[512];
            if (sim_pick_text_file(picked, sizeof(picked))) {
                sim_send_tty_file(sim, picked);
            } else {
                h10_panel_toast(&sim->panel, "CANCELLED (OR DRAG & DROP .bas/.txt FILE)");
            }
            break;
        }
        case H10_ACT_SEND_SAMPLE_BAS:
            sim_send_sample_bas(sim, act.param);
            break;
        case H10_ACT_CLEAR_CONSOLE:
            h10_console_clear(&sim->con);
            h10_panel_toast(&sim->panel, "CONSOLE CLEARED");
            break;
        case H10_ACT_QUIT:
            sim->quit = true;
            break;
    }
}

static void handle_console_keydown(h10_sim_t *sim, const SDL_KeyboardEvent *ke) {
    SDL_Keycode sym = ke->keysym.sym;
    Uint16 mod = ke->keysym.mod;

    if (mod & KMOD_CTRL) {
        if (sym >= SDLK_a && sym <= SDLK_z) {
            if ((mod & KMOD_SHIFT) && sym == SDLK_l) {
                h10_console_clear(&sim->con);
                return;
            }
            uint8_t ctrl_byte = (uint8_t)((sym - SDLK_a) + 1);
            h10_console_push_rx(&sim->con, ctrl_byte);
            return;
        }
    }

    switch (sym) {
        case SDLK_RETURN:
        case SDLK_KP_ENTER:
            h10_console_push_rx(&sim->con, sim->con.cr_mode ? '\r' : '\n');
            break;
        case SDLK_BACKSPACE:
            h10_console_push_rx(&sim->con, '\b');
            break;
        case SDLK_TAB:
            h10_console_push_rx(&sim->con, '\t');
            break;
        case SDLK_ESCAPE:
            h10_console_push_rx(&sim->con, 0x1Bu);
            break;
        default:
            break;
    }
}

static void handle_event(h10_sim_t *sim, const SDL_Event *ev) {
    switch (ev->type) {
        case SDL_QUIT:
            sim->quit = true;
            break;

        case SDL_WINDOWEVENT:
            if (ev->window.event == SDL_WINDOWEVENT_CLOSE) {
                if (ev->window.windowID == sim->panel_win_id) {
                    sim->quit = true;
                } else if (ev->window.windowID == sim->con_win_id) {
                    sim_set_console_visible(sim, false);
                }
            } else if (ev->window.event == SDL_WINDOWEVENT_FOCUS_GAINED) {
                sim->con_focused = (ev->window.windowID == sim->con_win_id);
            } else if (ev->window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                if (ev->window.windowID == sim->con_win_id) {
                    sim->con_focused = false;
                }
            }
            break;

        case SDL_MOUSEMOTION:
            if (ev->motion.windowID == sim->panel_win_id) {
                h10_panel_on_mouse_move(&sim->panel, ev->motion.x, ev->motion.y);
            }
            break;

        case SDL_MOUSEBUTTONDOWN:
            if (ev->button.button == SDL_BUTTON_LEFT &&
                ev->button.windowID == sim->panel_win_id) {
                h10_panel_action_t act = h10_panel_on_click(
                    &sim->panel, &sim->cpu, ev->button.x, ev->button.y);
                sim_apply_action(sim, act);
            }
            break;

        case SDL_DROPFILE:
            if (ev->drop.file) {
                if (has_text_ext(ev->drop.file)) {
                    sim_send_tty_file(sim, ev->drop.file);
                } else {
                    sim->has_start_pc = false;
                    if (sim_load_program(sim, ev->drop.file)) {
                        sim_update_titles(sim);
                    }
                }
                SDL_free(ev->drop.file);
            }
            break;

        case SDL_TEXTINPUT:
            if (ev->text.windowID == sim->con_win_id) {
                const char *s = ev->text.text;
                while (*s) {
                    unsigned char uc = (unsigned char)*s++;
                    if (uc >= 0x20u && uc <= 0x7Eu) {
                        h10_console_push_rx(&sim->con, uc);
                    }
                }
            }
            break;

        case SDL_KEYDOWN: {
            SDL_Keycode sym = ev->key.keysym.sym;
            if (sym == SDLK_F5) {
                h10_panel_action_t a = {
                    sim->cpu.panel.running ? H10_ACT_STOP : H10_ACT_RUN, 0
                };
                sim_apply_action(sim, a);
                break;
            } else if (sym == SDLK_F6) {
                h10_panel_action_t a = {H10_ACT_STOP, 0};
                sim_apply_action(sim, a);
                break;
            } else if (sym == SDLK_F10) {
                h10_panel_action_t a = {H10_ACT_STEP, 0};
                sim_apply_action(sim, a);
                break;
            } else if (sym == SDLK_F2) {
                h10_panel_action_t a = {H10_ACT_RESET, 0};
                sim_apply_action(sim, a);
                break;
            } else if (sym == SDLK_F9) {
                h10_panel_action_t a = {H10_ACT_TOGGLE_CONSOLE, 0};
                sim_apply_action(sim, a);
                break;
            }

            if (ev->key.windowID == sim->con_win_id) {
                handle_console_keydown(sim, &ev->key);
            } else if (ev->key.windowID == sim->panel_win_id) {
                if (sym == SDLK_ESCAPE) {
                    if (sim->panel.open_menu >= 0) sim->panel.open_menu = -1;
                    else                           sim->quit = true;
                } else if (sym == SDLK_SPACE && !sim->cpu.panel.running) {
                    h10_panel_action_t a = {H10_ACT_STEP, 0};
                    sim_apply_action(sim, a);
                }
            }
            break;
        }

        default:
            break;
    }
}

static uint32_t steps_for_frame(h10_speed_t spd, uint32_t frame_idx) {
    switch (spd) {
        case H10_SPEED_SLOW: return ((frame_idx % 3u) == 0u) ? 1u : 0u;
        case H10_SPEED_MED:  return 33u;
        case H10_SPEED_REAL: return 5833u;
        case H10_SPEED_MAX:  return 33333u;
        default:             return 5833u;
    }
}

int main(int argc, char **argv) {
    h10_hal_init(NULL);

    uint32_t mem_kw = 32u;
    bool ext_enabled = true;
    uint16_t org = 0x0000u;
    uint16_t start_pc = 0x0000u;
    bool has_start = false;
    uint16_t dsw = 0x0000u;
    bool force_raw = false;
    bool little_endian = false;
    bool auto_run = false;
    h10_speed_t speed = H10_SPEED_REAL;
    h10_con_theme_t theme = H10_CON_THEME_AMBER;
    bool tty_cr = false;
    bool tty_7bit = false;
    bool tty_echo = true;
    int scale = 1;
    const char *bin_path = NULL;
    const char *ptr_path = NULL;
    const char *ptp_path = NULL;
    const char *tty_in_path = NULL;
    const char *tty_out_path = NULL;

    for (int i = 1; i < argc; ++i) {
        const char *a = argv[i];
        if (strcmp(a, "-h") == 0 || strcmp(a, "--help") == 0) {
            print_usage();
            return 0;
        } else if (strcmp(a, "-M") == 0 && i + 1 < argc) {
            unsigned long kw = strtoul(argv[++i], NULL, 10);
            if (!h10_mem_kw_valid((uint32_t)kw)) {
                fprintf(stderr, "h10sim: invalid -M value (allowed: 4,8,12,16,20,24,28,32)\n");
                return 1;
            }
            mem_kw = (uint32_t)kw;
        } else if (strcmp(a, "--basic") == 0) {
            ext_enabled = false;
        } else if (strcmp(a, "-a") == 0 && i + 1 < argc) {
            if (!parse_hex_range(argv[++i], H10_MEM_MASK, &org)) {
                fprintf(stderr, "h10sim: invalid -a\n"); return 1;
            }
        } else if (strcmp(a, "-s") == 0 && i + 1 < argc) {
            if (!parse_hex_range(argv[++i], H10_MEM_MASK, &start_pc)) {
                fprintf(stderr, "h10sim: invalid -s\n"); return 1;
            }
            has_start = true;
        } else if (strcmp(a, "-w") == 0 && i + 1 < argc) {
            if (!parse_hex_range(argv[++i], 0xFFFFul, &dsw)) {
                fprintf(stderr, "h10sim: invalid -w\n"); return 1;
            }
        } else if (strcmp(a, "-t") == 0 && i + 1 < argc) {
            ptr_path = argv[++i];
        } else if (strcmp(a, "-p") == 0 && i + 1 < argc) {
            ptp_path = argv[++i];
        } else if (strcmp(a, "--raw") == 0) {
            force_raw = true;
        } else if (strcmp(a, "--le") == 0) {
            little_endian = true;
        } else if (strcmp(a, "--run") == 0) {
            auto_run = true;
        } else if (strcmp(a, "--speed") == 0 && i + 1 < argc) {
            const char *s = argv[++i];
            if (strcmp(s, "slow") == 0)      speed = H10_SPEED_SLOW;
            else if (strcmp(s, "med") == 0)  speed = H10_SPEED_MED;
            else if (strcmp(s, "real") == 0) speed = H10_SPEED_REAL;
            else if (strcmp(s, "max") == 0)  speed = H10_SPEED_MAX;
            else { fprintf(stderr, "h10sim: unknown --speed '%s'\n", s); return 1; }
        } else if (strcmp(a, "--theme") == 0 && i + 1 < argc) {
            const char *t = argv[++i];
            if (strcmp(t, "amber") == 0)      theme = H10_CON_THEME_AMBER;
            else if (strcmp(t, "green") == 0) theme = H10_CON_THEME_GREEN;
            else if (strcmp(t, "paper") == 0) theme = H10_CON_THEME_PAPER;
            else { fprintf(stderr, "h10sim: unknown --theme '%s'\n", t); return 1; }
        } else if (strcmp(a, "--tty-cr") == 0) {
            tty_cr = true;
        } else if (strcmp(a, "--tty-7bit") == 0) {
            tty_7bit = true;
        } else if (strcmp(a, "--tty-echo") == 0) {
            tty_echo = true;
        } else if (strcmp(a, "--no-tty-echo") == 0) {
            tty_echo = false;
        } else if (strcmp(a, "--tty-in") == 0 && i + 1 < argc) {
            tty_in_path = argv[++i];
        } else if (strcmp(a, "--tty-out") == 0 && i + 1 < argc) {
            tty_out_path = argv[++i];
        } else if (strcmp(a, "--scale") == 0 && i + 1 < argc) {
            scale = atoi(argv[++i]);
            if (scale < 1) scale = 1;
            if (scale > 2) scale = 2;
        } else if (a[0] == '-') {
            fprintf(stderr, "h10sim: unknown option '%s'\n", a);
            return 1;
        } else {
            bin_path = a;
        }
    }

    h10_sim_t *sim = (h10_sim_t *)calloc(1, sizeof(h10_sim_t));
    if (!sim) {
        fprintf(stderr, "h10sim: out of memory\n");
        return 1;
    }

    h10_cpu_init(&sim->cpu, ext_enabled);
    h10_cpu_set_mem_words(&sim->cpu, mem_kw * 1024u);
    sim->cpu.dsw = dsw;

    h10_console_init(&sim->con);
    sim->con.theme      = theme;
    sim->con.cr_mode    = tty_cr;
    sim->con.mask_7bit  = tty_7bit;
    sim->con.local_echo = tty_echo;
    h10_console_attach(&sim->con, &sim->cpu);

    if (tty_out_path) {
        sim->tty_log_fp = fopen(tty_out_path, "wb");
        if (sim->tty_log_fp) {
            sim->con.mirror_tx  = tty_log_mirror;
            sim->con.mirror_ctx = sim->tty_log_fp;
        }
    }

    h10_panel_init(&sim->panel);
    sim->panel.speed   = speed;
    sim->load_org      = org;
    sim->start_pc      = start_pc;
    sim->has_start_pc  = has_start;
    sim->force_raw     = force_raw;
    sim->little_endian = little_endian;
    sim->ptp_out_path  = ptp_path;

    if (ptr_path) {
        size_t plen = 0;
        if (h10_read_file(ptr_path, &sim->ptr_data, &plen) != 0) {
            fprintf(stderr, "h10sim: cannot read PTR file '%s'\n", ptr_path);
            if (sim->tty_log_fp) fclose(sim->tty_log_fp);
            free(sim);
            return 1;
        }
        sim->cpu.ptr_buf = sim->ptr_data;
        sim->cpu.ptr_len = plen;
        sim->cpu.ptr_pos = 0;
    }

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) {
        fprintf(stderr, "h10sim: SDL_Init failed: %s\n", SDL_GetError());
        if (sim->ptr_data) free(sim->ptr_data);
        if (sim->tty_log_fp) fclose(sim->tty_log_fp);
        free(sim);
        return 1;
    }

    char *bpath = SDL_GetBasePath();
    if (bpath) {
        snprintf(sim->base_dir, sizeof(sim->base_dir), "%.500s", bpath);
        SDL_free(bpath);
    }

    sim->panel_win = SDL_CreateWindow(
        "HITAC 10 Front Panel",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        H10_PANEL_WIDTH * scale, H10_PANEL_HEIGHT * scale,
        SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);
    if (!sim->panel_win) {
        fprintf(stderr, "h10sim: SDL_CreateWindow(panel) failed: %s\n", SDL_GetError());
        SDL_Quit();
        free(sim);
        return 1;
    }
    sim->panel_ren = SDL_CreateRenderer(
        sim->panel_win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!sim->panel_ren) {
        sim->panel_ren = SDL_CreateRenderer(sim->panel_win, -1, SDL_RENDERER_SOFTWARE);
    }
    SDL_RenderSetLogicalSize(sim->panel_ren, H10_PANEL_WIDTH, H10_PANEL_HEIGHT);
    sim->panel_tex = SDL_CreateTexture(
        sim->panel_ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
        H10_PANEL_WIDTH, H10_PANEL_HEIGHT);
    sim->panel_win_id = SDL_GetWindowID(sim->panel_win);

    int px = 100, py = 100;
    SDL_GetWindowPosition(sim->panel_win, &px, &py);
    sim->con_win = SDL_CreateWindow(
        "HITAC 10 Serial Console (ASR-33 TTY)",
        px + H10_PANEL_WIDTH * scale + 20, py,
        H10_CON_WIDTH * scale, H10_CON_HEIGHT * scale,
        SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);
    if (sim->con_win) {
        sim->con_ren = SDL_CreateRenderer(
            sim->con_win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
        if (!sim->con_ren) {
            sim->con_ren = SDL_CreateRenderer(sim->con_win, -1, SDL_RENDERER_SOFTWARE);
        }
        SDL_RenderSetLogicalSize(sim->con_ren, H10_CON_WIDTH, H10_CON_HEIGHT);
        sim->con_tex = SDL_CreateTexture(
            sim->con_ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
            H10_CON_WIDTH, H10_CON_HEIGHT);
        sim->con_win_id = SDL_GetWindowID(sim->con_win);
    }

    SDL_StartTextInput();

    if (bin_path) {
        sim_load_program(sim, bin_path);
    } else {
        h10_cpu_reset(&sim->cpu, start_pc);
        h10_panel_toast(&sim->panel, "READY: File menu or Drag & Drop .bin | F5=RUN F10=STEP");
    }
    sim_update_titles(sim);

    if (tty_in_path) {
        sim_send_tty_file(sim, tty_in_path);
    }
    if (auto_run && bin_path) {
        sim->cpu.panel.running = true;
    }

    Uint32 last_ips_ms = SDL_GetTicks();
    uint64_t last_inst = sim->cpu.inst_count;
    uint32_t frame_idx = 0;

    while (!sim->quit) {
        Uint32 frame_start = SDL_GetTicks();
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            handle_event(sim, &ev);
        }

        if (sim->cpu.panel.running) {
            uint32_t budget = steps_for_frame(sim->panel.speed, frame_idx);
            for (uint32_t s = 0; s < budget; ++s) {
                h10_step_result_t sr = h10_cpu_step(&sim->cpu);
                if (sr != H10_STEP_OK) {
                    sim->cpu.panel.running = false;
                    if (sr == H10_STEP_HALT) {
                        h10_panel_toast(&sim->panel, "CPU HALTED (HLT)");
                    } else if (sr == H10_STEP_OPCODE_ERR) {
                        h10_panel_toast(&sim->panel, "STOPPED: OPCODE ERROR (OE)");
                    } else if (sr == H10_STEP_ADDR_ERR) {
                        h10_panel_toast(&sim->panel, "STOPPED: ADDRESS ERROR (AE)");
                    }
                    break;
                }
            }
        }

        Uint32 now = SDL_GetTicks();
        if (now - last_ips_ms >= 250u) {
            uint64_t delta = sim->cpu.inst_count - last_inst;
            sim->panel.measured_ips = (uint32_t)((delta * 1000ULL) / (uint64_t)(now - last_ips_ms));
            last_inst = sim->cpu.inst_count;
            last_ips_ms = now;
        }

        h10_panel_update_lamps(&sim->panel, &sim->cpu);
        h10_panel_render(&sim->panel, &sim->cpu, &sim->con);
        SDL_UpdateTexture(sim->panel_tex, NULL, sim->panel.fb,
                          H10_PANEL_WIDTH * (int)sizeof(uint32_t));
        SDL_RenderClear(sim->panel_ren);
        SDL_RenderCopy(sim->panel_ren, sim->panel_tex, NULL, NULL);
        SDL_RenderPresent(sim->panel_ren);

        if (sim->con_win && sim->panel.console_visible) {
            h10_console_render(&sim->con, sim->con_focused);
            SDL_UpdateTexture(sim->con_tex, NULL, sim->con.fb,
                              H10_CON_WIDTH * (int)sizeof(uint32_t));
            SDL_RenderClear(sim->con_ren);
            SDL_RenderCopy(sim->con_ren, sim->con_tex, NULL, NULL);
            SDL_RenderPresent(sim->con_ren);
        }

        frame_idx++;
        Uint32 elapsed = SDL_GetTicks() - frame_start;
        if (elapsed < 16u) {
            SDL_Delay(16u - elapsed);
        }
    }

    SDL_StopTextInput();

    if (sim->ptp_out_path && sim->cpu.ptp_len > 0) {
        if (h10_write_file(sim->ptp_out_path, sim->cpu.ptp_buf, sim->cpu.ptp_len) != 0) {
            fprintf(stderr, "h10sim: failed to write PTP file '%s'\n", sim->ptp_out_path);
        }
    }

    if (sim->con_tex)   SDL_DestroyTexture(sim->con_tex);
    if (sim->con_ren)   SDL_DestroyRenderer(sim->con_ren);
    if (sim->con_win)   SDL_DestroyWindow(sim->con_win);
    if (sim->panel_tex) SDL_DestroyTexture(sim->panel_tex);
    if (sim->panel_ren) SDL_DestroyRenderer(sim->panel_ren);
    if (sim->panel_win) SDL_DestroyWindow(sim->panel_win);
    SDL_Quit();

    if (sim->tty_log_fp) fclose(sim->tty_log_fp);
    if (sim->ptr_data)   free(sim->ptr_data);
    h10_console_free(&sim->con);
    h10_cpu_free_io(&sim->cpu);
    free(sim);
    return 0;
}
