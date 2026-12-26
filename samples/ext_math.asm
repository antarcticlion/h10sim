// HITAC 10 32KW Extended Instruction & Upper-Page Test
// Page 1 (0x0200) calls a subroutine placed in Page 63 (0x7E00) via indirect BAL,
// computes (1234 * 56) / 100 -> quotient=691 (0x02B3), remainder=4 (0x0004),
// and stores the 32-bit pair into the top of 32KW RAM (0x7FFE..0x7FFF).
        ORG X"0020"
SUBPTR  DC  HISUB       // Page-0 pointer to Page 63 subroutine
TOPPTR  DC  X"7FFE"     // Page-0 pointer to top 2 words of 32KW RAM

        ORG X"0200"
BGN     BAL ,I SUBPTR   // Cross-page call to 0x7E00
        LD  ,I TOPPTR   // Load AC=[0x7FFE] (remainder=4), EC=[0x7FFF] (quotient=691)
        ST  TMP_R
        STE TMP_Q
        L   TMP_Q       // AC = 0x02B3 (691)
        LE  TMP_R       // EC = 0x0004 (4)
        HLT

TMP_Q   DC  0
TMP_R   DC  0

// Page 63 (last 512-word page of 32KW address space: 0x7E00..0x7FFF)
        ORG X"7E00"
HISUB   DC  0           // Return address slot written by BAL
        LE  VAL_A
        M   VAL_B       // AC:EC = 1234 * 56 = 69104 (0x00010DF0)
        D   VAL_C       // EC = 691 (0x02B3), AC = 4 (0x0004)
        STD ,I TOPPTR   // [0x7FFE]=AC (4), [0x7FFF]=EC (691)
        B   ,I HISUB    // Return to Page 1

VAL_A   DC  1234
VAL_B   DC  56
VAL_C   DC  100
        END BGN
