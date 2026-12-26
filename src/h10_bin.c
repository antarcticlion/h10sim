#include "hitac10.h"
#include "h10_hal.h"

#include <stdlib.h>
#include <string.h>

static uint16_t rd_be16(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static uint16_t rd_le16(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[1] << 8) | (uint16_t)p[0]);
}

static void wr_be16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)(v & 0xFFu);
}

static void wr_le16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)(v >> 8);
}

int h10_bin_load_mem(const uint8_t *data, size_t len,
                     uint16_t *mem, uint32_t mem_words, uint16_t default_org,
                     bool force_raw, bool little_endian,
                     h10_bin_info_t *out_info) {
    if (!data || !mem) return -1;
    if (mem_words == 0 || mem_words > H10_MEM_WORDS) {
        mem_words = H10_MEM_WORDS;
    }

    if (!force_raw && len >= H10X_HEADER_SIZE &&
        data[0] == 'H' && data[1] == '1' && data[2] == '0' && data[3] == 0x01u) {
        uint16_t org   = rd_be16(data + 4);
        uint16_t entry = rd_be16(data + 6);
        uint16_t count = rd_be16(data + 8);
        size_t need = H10X_HEADER_SIZE + (size_t)count * 2u;
        if (len < need || (uint32_t)org + (uint32_t)count > mem_words) {
            return -2;
        }
        const uint8_t *p = data + H10X_HEADER_SIZE;
        for (uint32_t i = 0; i < (uint32_t)count; ++i) {
            mem[org + i] = rd_be16(p + (size_t)i * 2u);
        }
        if (out_info) {
            out_info->origin = org;
            out_info->entry = entry & H10_MEM_MASK;
            out_info->word_count = count;
            out_info->is_h10x = true;
        }
        return 0;
    }

    if ((len & 1u) != 0) return -3;
    size_t words = len / 2u;
    if ((uint32_t)default_org + (uint32_t)words > mem_words) {
        return -2;
    }
    for (size_t i = 0; i < words; ++i) {
        mem[default_org + i] = little_endian
            ? rd_le16(data + i * 2u)
            : rd_be16(data + i * 2u);
    }
    if (out_info) {
        out_info->origin = default_org;
        out_info->entry = default_org & H10_MEM_MASK;
        out_info->word_count = (uint16_t)words;
        out_info->is_h10x = false;
    }
    return 0;
}

int h10_bin_save_h10x(const char *path, const uint16_t *mem,
                      uint16_t origin, uint16_t entry, uint16_t word_count) {
    if ((uint32_t)origin + (uint32_t)word_count > H10_MEM_WORDS) return -1;
    size_t total = H10X_HEADER_SIZE + (size_t)word_count * 2u;
    uint8_t *buf = (uint8_t *)malloc(total);
    if (!buf) return -1;
    buf[0] = 'H'; buf[1] = '1'; buf[2] = '0'; buf[3] = 0x01u;
    wr_be16(buf + 4, origin);
    wr_be16(buf + 6, entry & H10_MEM_MASK);
    wr_be16(buf + 8, word_count);
    for (uint32_t i = 0; i < (uint32_t)word_count; ++i) {
        wr_be16(buf + H10X_HEADER_SIZE + (size_t)i * 2u, mem[origin + i]);
    }
    int rc = h10_write_file(path, buf, total);
    free(buf);
    return rc;
}

int h10_bin_save_raw(const char *path, const uint16_t *mem,
                     uint16_t origin, uint16_t word_count, bool little_endian) {
    if ((uint32_t)origin + (uint32_t)word_count > H10_MEM_WORDS) return -1;
    size_t total = (size_t)word_count * 2u;
    uint8_t *buf = (uint8_t *)malloc(total > 0 ? total : 1u);
    if (!buf) return -1;
    for (uint32_t i = 0; i < (uint32_t)word_count; ++i) {
        if (little_endian) wr_le16(buf + (size_t)i * 2u, mem[origin + i]);
        else               wr_be16(buf + (size_t)i * 2u, mem[origin + i]);
    }
    int rc = h10_write_file(path, buf, total);
    free(buf);
    return rc;
}
