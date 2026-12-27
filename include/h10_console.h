#ifndef H10_CONSOLE_H
#define H10_CONSOLE_H

#include "hitac10.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define H10_CON_COLS   80
#define H10_CON_ROWS   25
#define H10_CON_WIDTH  640
#define H10_CON_HEIGHT 448
#define H10_CON_RX_CAP 512

typedef enum {
    H10_CON_THEME_AMBER = 0,
    H10_CON_THEME_GREEN,
    H10_CON_THEME_PAPER
} h10_con_theme_t;

typedef struct {
    char            cells[H10_CON_ROWS][H10_CON_COLS];
    int             cur_x;
    int             cur_y;
    h10_con_theme_t theme;

    uint8_t         rx_q[H10_CON_RX_CAP];
    size_t          rx_head;
    size_t          rx_tail;
    uint8_t        *rx_stream_buf;
    size_t          rx_stream_len;
    size_t          rx_stream_pos;

    bool            cr_mode;
    bool            mask_7bit;
    bool            local_echo;
    bool            tx_prev_cr;

    uint32_t        rx_flash;
    uint32_t        tx_flash;
    uint32_t        bel_flash;
    uint64_t        rx_total;
    uint64_t        tx_total;
    uint32_t        frame_tick;

    void (*mirror_tx)(void *ctx, uint8_t b);
    void *mirror_ctx;

    uint32_t        fb[H10_CON_WIDTH * H10_CON_HEIGHT];
} h10_console_t;

void   h10_console_init(h10_console_t *con);
void   h10_console_clear(h10_console_t *con);
void   h10_console_attach(h10_console_t *con, h10_cpu_t *cpu);
bool   h10_console_push_rx(h10_console_t *con, uint8_t byte);
void   h10_console_push_str(h10_console_t *con, const char *s);
size_t h10_console_rx_pending(const h10_console_t *con);
void   h10_console_put_tx(h10_console_t *con, uint8_t byte);
void   h10_console_free(h10_console_t *con);
void   h10_console_stop_stream(h10_console_t *con);
bool   h10_console_stream_bytes(h10_console_t *con, const uint8_t *data, size_t len);
bool   h10_console_stream_file(h10_console_t *con, const char *path);
size_t h10_console_stream_remaining(const h10_console_t *con);
void   h10_console_render(h10_console_t *con, bool focused);

#endif /* H10_CONSOLE_H */
