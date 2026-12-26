#ifndef H10_DISASM_H
#define H10_DISASM_H

#include <stddef.h>
#include <stdint.h>

void h10_disasm_inst(uint16_t addr, uint16_t word, char *out, size_t cap);

#endif /* H10_DISASM_H */
