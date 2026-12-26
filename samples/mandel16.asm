// HITAC 10 Mandelbrot Set (80x24, 16-Level ASCII Art, S=90 Fixed-Point)
// Identical algorithm & output to examples/hitac10_tinybasic/{bas/mandel.bas,c/mandel.c}
        ORG X"0200"

BGN     L   C_Y0
        ST  VY
        L   C_24M
        ST  RCNT

RLOOP   L   C_X0
        ST  VX
        L   C_80M
        ST  CCNT

CLOOP   L   VX
        ST  VA
        L   VY
        ST  VB
        L   C_0
        ST  VK

KLOOP   // if (k >= 15) break
        L   VK
        S   C_15
        KMA             // skip if AC < 0 (k < 15)
        B   KDONE

        // if (a > 180) break  <=> if (180 - a < 0)
        L   C_180
        S   VA
        KPA             // skip if AC >= 0 (a <= 180)
        B   KDONE
        // if (a < -180) break <=> if (a + 180 < 0)
        L   VA
        A   C_180
        KPA             // skip if AC >= 0 (a >= -180)
        B   KDONE
        // if (b > 180) break  <=> if (180 - b < 0)
        L   C_180
        S   VB
        KPA
        B   KDONE
        // if (b < -180) break <=> if (b + 180 < 0)
        L   VB
        A   C_180
        KPA
        B   KDONE

        // u = (a * a) / 90
        LE  VA
        M   VA
        D   C_90
        STE VU

        // v = (b * b) / 90
        LE  VB
        M   VB
        D   C_90
        STE VV

        // if (u + v > 360) break <=> if (360 - (u+v) < 0)
        L   VU
        A   VV
        ST  VT
        L   C_360
        S   VT
        KPA             // skip if AC >= 0 (u+v <= 360)
        B   KDONE

        // b = (a * b) / 45 + y
        LE  VA
        M   VB
        D   C_45
        STE VT
        L   VT
        A   VY
        ST  VB

        // a = u - v + x
        L   VU
        S   VV
        A   VX
        ST  VA

        // k++
        KCT VK
        NE
        B   KLOOP

KDONE   // putchar(RAMP16[k])
        L   RAMP_P
        A   VK
        ST  PTR
        L   ,I PTR
        BAL PUTC

        // x += 4; next col
        L   VX
        A   C_4
        ST  VX
        KCT CCNT
        B   CLOOP

        // putchar('\n')
        L   C_NL
        BAL PUTC

        // y += 10; next row
        L   VY
        A   C_10
        ST  VY
        KCT RCNT
        B   RLOOP

        HLT

// Subroutine: output AC low byte to TTY
PUTC    DC  0
PUTCW   KTO
        B   PUTCW
        WTO
        B   ,I PUTC

// Constants & variables (all within Page 1: 0x0200..0x03FF)
C_0     DC  0
C_4     DC  4
C_10    DC  10
C_15    DC  15
C_45    DC  45
C_90    DC  90
C_180   DC  180
C_360   DC  360
C_Y0    DC  -120
C_X0    DC  -208
C_24M   DC  -24
C_80M   DC  -80
C_NL    DC  10
RAMP_P  DC  RAMP16

RCNT    DC  0
CCNT    DC  0
VY      DC  0
VX      DC  0
VA      DC  0
VB      DC  0
VK      DC  0
VU      DC  0
VV      DC  0
VT      DC  0
PTR     DC  0

// 16 distinct ASCII intensity levels: " .'`:-~=+*o#%&$@"
RAMP16  DC  32, 46, 39, 96, 58, 45, 126, 61
        DC  43, 42, 111, 35, 37, 38, 36, 64

        END BGN
