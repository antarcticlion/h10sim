#ifndef H10_PANEL_H
#define H10_PANEL_H

#include "hitac10.h"
#include "h10_console.h"

#include <stdbool.h>
#include <stdint.h>

#define H10_PANEL_WIDTH   640
#define H10_PANEL_HEIGHT  480

typedef enum {
    H10_SPEED_SLOW = 0,
    H10_SPEED_MED,
    H10_SPEED_REAL,
    H10_SPEED_MAX
} h10_speed_t;

typedef enum {
    H10_ACT_NONE = 0,
    H10_ACT_RUN,
    H10_ACT_STOP,
    H10_ACT_STEP,
    H10_ACT_RESET,
    H10_ACT_SET_PC,
    H10_ACT_SET_MAR,
    H10_ACT_EXAMINE,
    H10_ACT_DEPOSIT,
    H10_ACT_CLR_ERR,
    H10_ACT_LOAD_SAMPLE,
    H10_ACT_RELOAD_FILE,
    H10_ACT_CLEAR_MEM,
    H10_ACT_SET_MEM_KW,
    H10_ACT_SET_EXT,
    H10_ACT_SET_SPEED,
    H10_ACT_TOGGLE_CONSOLE,
    H10_ACT_SET_CON_THEME,
    H10_ACT_TOGGLE_TTY_CR,
    H10_ACT_TOGGLE_TTY_7BIT,
    H10_ACT_TOGGLE_TTY_ECHO,
    H10_ACT_SEND_TTY_FILE,
    H10_ACT_SEND_SAMPLE_BAS,
    H10_ACT_CLEAR_CONSOLE,
    H10_ACT_QUIT
} h10_panel_action_type_t;

typedef struct {
    h10_panel_action_type_t type;
    int                     param;
} h10_panel_action_t;

typedef struct {
    float b_addr[15];
    float b_ac[16];
    float b_ec[16];
    float b_ir[16];
    float b_run;
    float b_stop;
    float b_carry;
    float b_ie;
    float b_err[4];
    float b_io[4];
    float b_mem_wr;

    int         open_menu;
    int         hover_x;
    int         hover_y;
    int         pressed_btn;
    uint32_t    press_timer;
    bool        show_mdr_on_ir;

    h10_speed_t speed;
    bool        console_visible;
    uint32_t    measured_ips;
    char        loaded_name[64];
    char        toast_msg[80];
    uint32_t    toast_timer;

    uint32_t    fb[H10_PANEL_WIDTH * H10_PANEL_HEIGHT];
} h10_panel_t;

void               h10_panel_init(h10_panel_t *p);
void               h10_panel_set_loaded_name(h10_panel_t *p, const char *path);
void               h10_panel_toast(h10_panel_t *p, const char *msg);
void               h10_panel_update_lamps(h10_panel_t *p, h10_cpu_t *cpu);
void               h10_panel_on_mouse_move(h10_panel_t *p, int x, int y);
h10_panel_action_t h10_panel_on_click(h10_panel_t *p, h10_cpu_t *cpu, int x, int y);
void               h10_panel_render(h10_panel_t *p, const h10_cpu_t *cpu, const h10_console_t *con);

#endif /* H10_PANEL_H */
