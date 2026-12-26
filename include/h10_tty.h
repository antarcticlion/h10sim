#ifndef H10_TTY_H
#define H10_TTY_H

#include "hitac10.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    const char *in_file;     /* NULL -> standard input (keyboard / pipe / redirect) */
    const char *out_file;    /* NULL -> standard output (terminal / pipe / redirect) */
    bool        cr_mode;     /* ASR-33 CR mode: RX \n->\r, TX \r/\r\n->\n */
    bool        mask_7bit;   /* Mask RX/TX to 7-bit ASCII (& 0x7F) */
    bool        local_echo;  /* Echo received TTY IN bytes to TTY OUT */
    int         eof_char;    /* -1 = none, or 0..255 byte to deliver on EOF */
    bool        eof_halt;    /* Halt cleanly if CPU polls TTY IN after EOF */
} h10_tty_config_t;

typedef struct {
    h10_tty_config_t cfg;

    /* File-backed input buffer (used when cfg.in_file != NULL) */
    uint8_t *in_buf;
    size_t   in_len;
    size_t   in_pos;

    /* File-backed output buffer (used when cfg.out_file != NULL) */
    uint8_t *out_buf;
    size_t   out_len;
    size_t   out_cap;

    bool     eof_reached;
    bool     eof_char_sent;
    bool     rx_prev_cr;
    bool     tx_prev_cr;
    bool     raw_active;
} h10_tty_dev_t;

/* Initialize TTY device with default stdio config */
void h10_tty_config_default(h10_tty_config_t *cfg);
int  h10_tty_open(h10_tty_dev_t *dev, const h10_tty_config_t *cfg);
void h10_tty_attach(h10_tty_dev_t *dev, h10_cpu_t *cpu);

/* Activate/deactivate interactive single-char mode around CPU run */
void h10_tty_enter_run(h10_tty_dev_t *dev);
void h10_tty_leave_run(h10_tty_dev_t *dev);

/* Flush file-backed output (if out_file != NULL) and release resources */
int  h10_tty_close(h10_tty_dev_t *dev);

#endif /* H10_TTY_H */
