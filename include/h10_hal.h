#ifndef H10_HAL_H
#define H10_HAL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define H10_STDIN_EMPTY (-1)
#define H10_STDIN_EOF   (-2)

void     h10_hal_init(const void *sgx_api_ptr);
void     h10_out(const char *s, size_t len);
void     h10_out_str(const char *s);
void     h10_outf(const char *fmt, ...);
void     h10_err(const char *s, size_t len);
void     h10_errf(const char *fmt, ...);

/* Standard I/O TTY inspection & raw mode control */
bool     h10_stdin_is_tty(void);
bool     h10_stdout_is_tty(void);
void     h10_tty_raw_begin(void);
void     h10_tty_raw_end(void);

/* Non-blocking 1-byte stdin read: 0..255 on data, H10_STDIN_EMPTY (-1), or H10_STDIN_EOF (-2) */
int      h10_stdin_read_byte(void);
/* Legacy alias returning -1 on empty/EOF */
int      h10_poll_char(void);
/* Line input (for interactive monitor): length or -1 on EOF/stop */
int      h10_getline(char *buf, size_t cap);

/* File I/O (caller frees *out_buf on success) */
int      h10_read_file(const char *path, uint8_t **out_buf, size_t *out_size);
int      h10_write_file(const char *path, const uint8_t *buf, size_t size);

bool     h10_stop_requested(void);
void     h10_yield(void);
void     h10_sleep_us(uint32_t us);
uint32_t h10_ms(void);

#endif /* H10_HAL_H */
