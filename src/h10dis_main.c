#include "hitac10.h"
#include "h10_disasm.h"
#include "h10_hal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void print_usage(void) {
    h10_out_str(
        "Usage: h10dis [options] <program.bin>\n"
        "  -a <hex>   Base word address for raw binary (0000..7FFF, default: 0000)\n"
        "  -s <hex>   Start disassemble word address (0000..7FFF)\n"
        "  -n <num>   Number of words to disassemble\n"
        "  -o <file>  Write disassembly to file instead of stdout\n"
        "  --raw      Force raw 16-bit binary\n"
        "  --le       Little-endian raw binary\n"
    );
}

static int app_run(int argc, char **argv) {
    const char *in_path = NULL;
    const char *out_path = NULL;
    uint16_t org = 0;
    uint16_t start = 0;
    bool has_start = false;
    unsigned limit = 0;
    bool force_raw = false;
    bool le_mode = false;

    for (int i = 1; i < argc; ++i) {
        const char *a = argv[i];
        if (strcmp(a, "-h") == 0 || strcmp(a, "--help") == 0) {
            print_usage();
            return 0;
        } else if (strcmp(a, "-a") == 0 && i + 1 < argc) {
            org = (uint16_t)(strtoul(argv[++i], NULL, 16) & H10_MEM_MASK);
        } else if (strcmp(a, "-s") == 0 && i + 1 < argc) {
            start = (uint16_t)(strtoul(argv[++i], NULL, 16) & H10_MEM_MASK);
            has_start = true;
        } else if (strcmp(a, "-n") == 0 && i + 1 < argc) {
            limit = (unsigned)strtoul(argv[++i], NULL, 10);
        } else if (strcmp(a, "-o") == 0 && i + 1 < argc) {
            out_path = argv[++i];
        } else if (strcmp(a, "--raw") == 0) {
            force_raw = true;
        } else if (strcmp(a, "--le") == 0) {
            le_mode = true;
        } else if (a[0] == '-') {
            h10_errf("h10dis: unknown option '%s'\n", a);
            return 1;
        } else {
            in_path = a;
        }
    }

    if (!in_path) {
        print_usage();
        return 1;
    }

    uint8_t *raw = NULL;
    size_t raw_len = 0;
    if (h10_read_file(in_path, &raw, &raw_len) != 0) {
        h10_errf("h10dis: cannot read '%s'\n", in_path);
        return 1;
    }

    uint16_t *mem = (uint16_t *)calloc(H10_MEM_WORDS, sizeof(uint16_t));
    if (!mem) {
        free(raw);
        h10_errf("h10dis: out of memory\n");
        return 1;
    }

    h10_bin_info_t info;
    int lrc = h10_bin_load_mem(raw, raw_len, mem, H10_MEM_WORDS,
                               org, force_raw, le_mode, &info);
    free(raw);
    if (lrc != 0) {
        h10_errf("h10dis: invalid binary '%s' (err=%d)\n", in_path, lrc);
        free(mem);
        return 1;
    }

    uint16_t cur = has_start ? (start & H10_MEM_MASK) : info.origin;
    unsigned count = (limit > 0) ? limit : (unsigned)info.word_count;
    if ((uint32_t)cur + count > H10_MEM_WORDS) {
        count = H10_MEM_WORDS - cur;
    }

    char *out_buf = NULL;
    size_t out_len = 0, out_cap = 0;

    char hdr[128];
    snprintf(hdr, sizeof(hdr),
             "; HITAC 10 Disassembly (32KW, %s, org=%04X, entry=%04X, %u words)\n",
             info.is_h10x ? "H10X" : "RAW", info.origin, info.entry, (unsigned)info.word_count);

    if (out_path) {
        out_cap = 4096u;
        out_buf = (char *)malloc(out_cap);
        if (out_buf) {
            size_t hl = strlen(hdr);
            memcpy(out_buf, hdr, hl);
            out_len = hl;
        }
    } else {
        h10_out_str(hdr);
    }

    for (unsigned i = 0; i < count && !h10_stop_requested(); ++i) {
        uint16_t addr = (uint16_t)(cur + i);
        char dis[64], line[96];
        h10_disasm_inst(addr, mem[addr], dis, sizeof(dis));
        int n = snprintf(line, sizeof(line), "%04X: %04X  %s\n", addr, mem[addr], dis);
        if (out_path && out_buf && n > 0) {
            if (out_len + (size_t)n + 1u > out_cap) {
                out_cap *= 2u;
                char *nb = (char *)realloc(out_buf, out_cap);
                if (!nb) break;
                out_buf = nb;
            }
            memcpy(out_buf + out_len, line, (size_t)n);
            out_len += (size_t)n;
        } else if (!out_path) {
            h10_out(line, (size_t)n);
        }
    }

    int rc = 0;
    if (out_path) {
        if (!out_buf || h10_write_file(out_path, (const uint8_t *)out_buf, out_len) != 0) {
            h10_errf("h10dis: failed to write '%s'\n", out_path);
            rc = 1;
        }
        free(out_buf);
    }

    free(mem);
    return rc;
}

#ifdef HITAC10_HOST_CLI
int main(int argc, char **argv) {
    h10_hal_init(NULL);
    return app_run(argc, argv);
}
#else
#include "sgx_api.h"
int sgx_main(const sgx_api_t *api, int argc, char **argv) {
    h10_hal_init(api);
    return app_run(argc, argv);
}
#endif
