#include "h10_disasm.h"
#include "hitac10.h"

#include <stdio.h>

static const char *mem_op_name(uint16_t op) {
    switch (op) {
        case H10_OP_L:   return "L";
        case H10_OP_A:   return "A";
        case H10_OP_S:   return "S";
        case H10_OP_N:   return "N";
        case H10_OP_X:   return "X";
        case H10_OP_O:   return "O";
        case H10_OP_ST:  return "ST";
        case H10_OP_B:   return "B";
        case H10_OP_BAL: return "BAL";
        case H10_OP_KCT: return "KCT";
        case H10_OP_SE:  return "SE";
        case H10_OP_LE:  return "LE";
        case H10_OP_LD:  return "LD";
        case H10_OP_AD:  return "AD";
        case H10_OP_SD:  return "SD";
        case H10_OP_M:   return "M";
        case H10_OP_D:   return "D";
        case H10_OP_STE: return "STE";
        case H10_OP_STD: return "STD";
        default:         return NULL;
    }
}

static const char *shift_op_name(uint16_t op) {
    switch (op) {
        case H10_OP_SRL:  return "SRL";
        case H10_OP_SLL:  return "SLL";
        case H10_OP_SRA:  return "SRA";
        case H10_OP_SLA:  return "SLA";
        case H10_OP_SRDL: return "SRDL";
        case H10_OP_SLDL: return "SLDL";
        case H10_OP_SRDA: return "SRDA";
        case H10_OP_SLDA: return "SLDA";
        default:          return NULL;
    }
}

void h10_disasm_inst(uint16_t addr, uint16_t w, char *out, size_t cap) {
    uint16_t op = (w >> 11) & 0x1Fu;

    const char *mname = mem_op_name(op);
    if (mname) {
        bool ind = (w & 0x0400u) != 0;
        bool cur = (w & 0x0200u) != 0;
        uint16_t off = w & H10_OFF_MASK;
        uint16_t target = cur ? (uint16_t)((addr & H10_PAGE_MASK) | off) : off;
        snprintf(out, cap, "%-5s %sX\"%04X\"%s",
                 mname,
                 ind ? ",I " : "",
                 target,
                 cur ? "" : " ; [P0]");
        return;
    }

    const char *sname = shift_op_name(op);
    if (sname && (w & 0x07F0u) == 0) {
        unsigned n = w & 0x0Fu;
        if (n == 0) n = 16u;
        snprintf(out, cap, "%-5s %u", sname, n);
        return;
    }

    if (op == H10_OP_CTRL) {
        switch (w) {
            case 0x6800u: snprintf(out, cap, "NE");     return;
            case 0x6900u: snprintf(out, cap, "LCAR");   return;
            case 0x6A00u: snprintf(out, cap, "SCAR");   return;
            case 0x6B00u: snprintf(out, cap, "LDSW");   return;
            case 0x6C00u: snprintf(out, cap, "SIM");    return;
            case 0x6D00u: snprintf(out, cap, "RIM");    return;
            case 0x6F00u: snprintf(out, cap, "HLT");    return;
            case 0x6841u: snprintf(out, cap, "KNC");    return;
            case 0x6861u: snprintf(out, cap, "KZC");    return;
            case 0x6842u: snprintf(out, cap, "KZA");    return;
            case 0x6862u: snprintf(out, cap, "KNA");    return;
            case 0x6844u: snprintf(out, cap, "KMA");    return;
            case 0x6864u: snprintf(out, cap, "KPA");    return;
            case 0x6888u: snprintf(out, cap, "KPE");    return;
            case 0x6884u: snprintf(out, cap, "KME");    return;
            case 0x6882u: snprintf(out, cap, "KAE");    return;
            case 0x6881u: snprintf(out, cap, "KOE");    return;
            case 0x68C8u: snprintf(out, cap, "KPEC");   return;
            case 0x68C4u: snprintf(out, cap, "KMEC");   return;
            case 0x68C2u: snprintf(out, cap, "KAEC");   return;
            case 0x68C1u: snprintf(out, cap, "KOEC");   return;
            case 0x68A8u: snprintf(out, cap, "KPE,R");  return;
            case 0x68A4u: snprintf(out, cap, "KME,R");  return;
            case 0x68A2u: snprintf(out, cap, "KAE,R");  return;
            case 0x68A1u: snprintf(out, cap, "KOE,R");  return;
            case 0x68E8u: snprintf(out, cap, "KPEC,R"); return;
            case 0x68E4u: snprintf(out, cap, "KMEC,R"); return;
            case 0x68E2u: snprintf(out, cap, "KAEC,R"); return;
            case 0x68E1u: snprintf(out, cap, "KOEC,R"); return;
            default: break;
        }
    }

    if (op == H10_OP_IO) {
        bool c = (w & 0x0010u) != 0;
        uint16_t b = w & (uint16_t)~0x0010u;
        const char *ion = NULL;
        switch (b) {
            case 0x7021u: ion = "KTR";  break;
            case 0x7022u: ion = "RTR";  break;
            case 0x7024u: ion = "STR";  break;
            case 0x7028u: ion = "DTR";  break;
            case 0x7041u: ion = "KTP";  break;
            case 0x7042u: ion = "CTP";  break;
            case 0x7044u: ion = "WTP";  break;
            case 0x7048u: ion = "DTP";  break;
            case 0x7061u: ion = "KTI";  break;
            case 0x7062u: ion = "STI";  break;
            case 0x7064u: ion = "RTI";  break;
            case 0x7066u: ion = "RTIF"; break;
            case 0x7081u: ion = "KTO";  break;
            case 0x7082u: ion = "CTO";  break;
            case 0x7084u: ion = "WTO";  break;
            case 0x7068u: ion = "WTO";  break;
            default: break;
        }
        if (ion) {
            snprintf(out, cap, c ? "%s ,C" : "%s", ion);
            return;
        }
    }

    snprintf(out, cap, "DC    X\"%04X\"", w);
}
