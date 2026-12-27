#define _POSIX_C_SOURCE 200809L

#include "h10_hal.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef HITAC10_HOST_CLI

#if defined(_WIN32)
#include <conio.h>
#include <io.h>
#elif defined(__unix__) || defined(__APPLE__)
#include <errno.h>
#include <sys/select.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

static bool           g_raw_saved = false;
static struct termios g_orig_tios;
static bool           g_atexit_registered = false;

static void restore_term_atexit(void) {
    if (g_raw_saved) {
        tcsetattr(STDIN_FILENO, TCSANOW, &g_orig_tios);
        g_raw_saved = false;
    }
}
#endif

static bool g_stdin_eof = false;

void h10_hal_init(const void *sgx_api_ptr) {
    (void)sgx_api_ptr;
    g_stdin_eof = false;
}

void h10_out(const char *s, size_t len) {
    if (len > 0) {
        fwrite(s, 1, len, stdout);
        fflush(stdout);
    }
}

void h10_out_str(const char *s) {
    h10_out(s, strlen(s));
}

void h10_outf(const char *fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n > 0) {
        size_t len = (size_t)n < sizeof(buf) ? (size_t)n : sizeof(buf) - 1;
        h10_out(buf, len);
    }
}

void h10_err(const char *s, size_t len) {
    if (len > 0) {
        fwrite(s, 1, len, stderr);
        fflush(stderr);
    }
}

void h10_errf(const char *fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n > 0) {
        size_t len = (size_t)n < sizeof(buf) ? (size_t)n : sizeof(buf) - 1;
        h10_err(buf, len);
    }
}

bool h10_stdin_is_tty(void) {
#if defined(_WIN32)
    return _isatty(_fileno(stdin)) != 0;
#elif defined(__unix__) || defined(__APPLE__)
    return isatty(STDIN_FILENO) != 0;
#else
    return true;
#endif
}

bool h10_stdout_is_tty(void) {
#if defined(_WIN32)
    return _isatty(_fileno(stdout)) != 0;
#elif defined(__unix__) || defined(__APPLE__)
    return isatty(STDOUT_FILENO) != 0;
#else
    return true;
#endif
}

void h10_tty_raw_begin(void) {
#if defined(__unix__) || defined(__APPLE__)
    if (!g_raw_saved && isatty(STDIN_FILENO)) {
        if (tcgetattr(STDIN_FILENO, &g_orig_tios) == 0) {
            struct termios raw = g_orig_tios;
            /* Disable canonical line buffering & local echo; keep ISIG for Ctrl-C */
            raw.c_lflag &= (tcflag_t)~(ICANON | ECHO);
            raw.c_cc[VMIN] = 0;
            raw.c_cc[VTIME] = 0;
            if (tcsetattr(STDIN_FILENO, TCSANOW, &raw) == 0) {
                g_raw_saved = true;
                if (!g_atexit_registered) {
                    atexit(restore_term_atexit);
                    g_atexit_registered = true;
                }
            }
        }
    }
#endif
}

void h10_tty_raw_end(void) {
#if defined(__unix__) || defined(__APPLE__)
    if (g_raw_saved) {
        tcsetattr(STDIN_FILENO, TCSANOW, &g_orig_tios);
        g_raw_saved = false;
    }
#endif
}

int h10_stdin_read_byte(void) {
    if (g_stdin_eof) return H10_STDIN_EOF;
#if defined(_WIN32)
    if (_isatty(_fileno(stdin))) {
        if (!_kbhit()) return H10_STDIN_EMPTY;
        int ch = _getch();
        if (ch == '\r') ch = '\n';
        return ch & 0xFF;
    } else {
        int ch = fgetc(stdin);
        if (ch == EOF) { g_stdin_eof = true; return H10_STDIN_EOF; }
        return ch & 0xFF;
    }
#elif defined(__unix__) || defined(__APPLE__)
    fd_set rfds;
    struct timeval tv = {0, 0};
    FD_ZERO(&rfds);
    FD_SET(STDIN_FILENO, &rfds);
    int r = select(STDIN_FILENO + 1, &rfds, NULL, NULL, &tv);
    if (r > 0) {
        unsigned char c = 0;
        ssize_t n = read(STDIN_FILENO, &c, 1);
        if (n == 1) {
            return (int)c;
        }
        if (n == 0) {
            g_stdin_eof = true;
            return H10_STDIN_EOF;
        }
        if (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) {
            g_stdin_eof = true;
            return H10_STDIN_EOF;
        }
    }
#endif
    return H10_STDIN_EMPTY;
}

int h10_poll_char(void) {
    int c = h10_stdin_read_byte();
    return (c >= 0) ? c : -1;
}

int h10_getline(char *buf, size_t cap) {
    if (!buf || cap == 0) return -1;
    if (!fgets(buf, (int)cap, stdin)) return -1;
    size_t n = strlen(buf);
    while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r')) {
        buf[--n] = '\0';
    }
    return (int)n;
}

int h10_read_file(const char *path, uint8_t **out_buf, size_t *out_size) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return -1;
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return -1; }
    long sz = ftell(fp);
    if (sz < 0) { fclose(fp); return -1; }
    rewind(fp);
    uint8_t *buf = (uint8_t *)malloc((size_t)sz + 1u);
    if (!buf) { fclose(fp); return -1; }
    size_t got = (sz > 0) ? fread(buf, 1, (size_t)sz, fp) : 0;
    fclose(fp);
    buf[got] = '\0';
    *out_buf = buf;
    *out_size = got;
    return 0;
}

int h10_write_file(const char *path, const uint8_t *buf, size_t size) {
    FILE *fp = fopen(path, "wb");
    if (!fp) return -1;
    size_t put = (size > 0) ? fwrite(buf, 1, size, fp) : 0;
    fclose(fp);
    return (put == size) ? 0 : -1;
}

bool h10_stop_requested(void) { return false; }
void h10_yield(void) {}
void h10_sleep_us(uint32_t us) {
#if defined(__unix__) || defined(__APPLE__)
    struct timespec ts;
    ts.tv_sec = (time_t)(us / 1000000u);
    ts.tv_nsec = (long)(us % 1000000u) * 1000L;
    nanosleep(&ts, NULL);
#else
    (void)us;
#endif
}

uint32_t h10_ms(void) {
#if defined(__unix__) || defined(__APPLE__)
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u);
#else
    return 0;
#endif
}

#else /* sgnano SGX ABI 5.47 */

#include "sgx_api.h"

static const sgx_api_t *g_api = NULL;
static bool             g_pipe_seen = false;
static bool             g_pipe_eof = false;

void h10_hal_init(const void *sgx_api_ptr) {
    g_api = (const sgx_api_t *)sgx_api_ptr;
    g_pipe_seen = false;
    g_pipe_eof = false;
}

void h10_out(const char *s, size_t len) {
    if (g_api && s && len > 0) {
        g_api->term_write(s, len);
    }
}

void h10_out_str(const char *s) {
    if (s) h10_out(s, strlen(s));
}

void h10_outf(const char *fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n > 0) {
        size_t len = (size_t)n < sizeof(buf) ? (size_t)n : sizeof(buf) - 1;
        h10_out(buf, len);
    }
}

void h10_err(const char *s, size_t len) {
    if (!g_api || !s || len == 0) return;
    if (g_api->term_write_err) {
        g_api->term_write_err(s, len);
    } else {
        g_api->term_write(s, len);
    }
}

void h10_errf(const char *fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n > 0) {
        size_t len = (size_t)n < sizeof(buf) ? (size_t)n : sizeof(buf) - 1;
        h10_err(buf, len);
    }
}

bool h10_stdin_is_tty(void) {
    if (!g_api) return true;
#if defined(SGX_RUN_PIPE)
    if (g_api->abi_minor >= 11 && g_api->run_context) {
        if (g_api->run_context() == SGX_RUN_PIPE) return false;
    }
#endif
    return !g_pipe_seen;
}

bool h10_stdout_is_tty(void) {
    if (!g_api) return true;
#if defined(SGX_ABI_MINOR) && SGX_ABI_MINOR >= 43
    if (g_api->abi_minor >= 43 && g_api->stdout_is_tty) {
        return g_api->stdout_is_tty() != 0;
    }
#endif
    return true;
}

void h10_tty_raw_begin(void) {
    /* On sgnano, api->key() is already single-key non-blocking */
}

void h10_tty_raw_end(void) {
}

int h10_stdin_read_byte(void) {
    if (!g_api) return H10_STDIN_EMPTY;
    if (g_pipe_eof) return H10_STDIN_EOF;

#if defined(SGX_ABI_MINOR) && SGX_ABI_MINOR >= 43
    if (g_api->abi_minor >= 43 && g_api->stdin_read) {
        uint8_t ch = 0;
        int n = g_api->stdin_read(&ch, 1);
        if (n > 0) {
            g_pipe_seen = true;
            return (int)ch;
        }
        if (n == 0) {
            if (g_pipe_seen || !h10_stdin_is_tty()) {
                g_pipe_eof = true;
                return H10_STDIN_EOF;
            }
        }
    }
#endif
    /* Interactive keyboard input */
    if (g_api->key) {
        int k = g_api->key();
        if (k > 0 && k < 256) return k;
    }
    return H10_STDIN_EMPTY;
}

int h10_poll_char(void) {
    int c = h10_stdin_read_byte();
    return (c >= 0) ? c : -1;
}

int h10_getline(char *buf, size_t cap) {
    if (!g_api || !buf || cap == 0) return -1;
    if (g_api->term_getline) {
        int n = g_api->term_getline(buf, cap);
        if (n < 0) return -1;
        while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r')) {
            buf[--n] = '\0';
        }
        return n;
    }
    return -1;
}

int h10_read_file(const char *path, uint8_t **out_buf, size_t *out_size) {
    if (!g_api || !path || !out_buf || !out_size) return -1;

    int fd = g_api->ra_open(path);
    if (fd >= 0) {
        int64_t sz = g_api->ra_size(fd);
        if (sz < 0 || sz > (4 * 1024 * 1024)) {
            g_api->ra_close(fd);
            return -1;
        }
        uint8_t *buf = (uint8_t *)malloc((size_t)sz + 1u);
        if (!buf) {
            g_api->ra_close(fd);
            return -1;
        }
        size_t pos = 0;
        while (pos < (size_t)sz) {
            size_t chunk = (size_t)sz - pos;
            if (chunk > 16384u) chunk = 16384u;
            int got = g_api->ra_read(fd, pos, buf + pos, chunk);
            if (got <= 0) {
                free(buf);
                g_api->ra_close(fd);
                return -1;
            }
            pos += (size_t)got;
        }
        g_api->ra_close(fd);
        buf[pos] = '\0';
        *out_buf = buf;
        *out_size = pos;
        return 0;
    }
    return -1;
}

int h10_write_file(const char *path, const uint8_t *buf, size_t size) {
    if (!g_api || !path) return -1;
    int rc = g_api->write_file(path, buf, size);
    return (rc < 0) ? -1 : 0;
}

bool h10_stop_requested(void) {
    return g_api ? g_api->stop_requested() : false;
}

void h10_yield(void) {
    if (g_api) g_api->yield();
}

void h10_sleep_us(uint32_t us) {
    if (g_api) g_api->sleep_us(us);
}

uint32_t h10_ms(void) {
    return g_api ? g_api->ms() : 0u;
}

#endif
