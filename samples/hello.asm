// HITAC 10 Hello World (ASR-33 TTY Output, 32KW Environment)
        ORG X"0200"
BGN     L   MSGADR
        ST  PTR
LOOP    L   ,I PTR
        KNA             // AC != 0 なら次をスキップ
        B   DONE        // 終端 0 で終了
WAIT    KTO             // TTY 出力準備完了待ち
        B   WAIT
        WTO             // 下位8bitを端末へ出力
        KCT PTR         // PTR++
        B   LOOP
DONE    HLT

MSGADR  DC  MSG
PTR     DC  0
MSG     DC  "HELLO, HITAC 10 (32KW) ON SGNANO!\n", 0
        END BGN
