// HITAC 10 Sieve of Eratosthenes (3..5121, ワーク領域 X"0400"..)
        ORG X"0200"
BGN     L   BUF
        ST  BCNT
        L   M2560
        ST  CNT
        L   N1
L1      ST  ,I BCNT
        KCT BCNT
        KCT CNT
        B   L1

        L   Z0
        ST  CNTI
        ST  CONT
        L   M2560
        ST  CNT
        L   BUF
        ST  BCNT
L4      L   ,I BCNT
        KNA
        B   L2
        L   N3
        A   CNTI
        A   CNTI
        ST  PRIM
        A   CNTI
        ST  K
L5      L   N2560
        S   K
        KPA
        B   L3
        L   BUF
        A   K
        ST  CLRP
        L   Z0
        ST  ,I CLRP
        L   PRIM
        A   K
        ST  K
        B   L5
L3      KCT CONT
L2      KCT CNTI
        KCT BCNT
        KCT CNT
        B   L4
        L   CONT        // 見つかった素数個数 (3..5121 で 684個 = 0x02AC) を AC へ
        HLT

BUF     DC  X"0400"
BCNT    DC  0
M2560   DC  -2560
N2560   DC  2560
CLRP    DC  0
CONT    DC  0
N3      DC  3
N1      DC  1
Z0      DC  0
CNT     DC  0
CNTI    DC  0
PRIM    DC  0
K       DC  0
        END BGN
