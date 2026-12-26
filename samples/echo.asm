// HITAC 10 TTY IN -> TTY OUT Echo (Interactive / Pipe / Redirect)
// Reads characters from TTY IN (stdin or --tty-in) and writes to TTY OUT (stdout or --tty-out).
// Stops cleanly on Ctrl-D (0x04), NUL (0x00), or --tty-eof-halt.
        ORG X"0200"
BGN     STI             // Start TTY input
WAITIN  KTI             // Wait for character
        B   WAITIN
        RTI ,C          // AC = char (upper 8 bits cleared)
        KNA             // Skip if AC != 0 (NUL terminates)
        B   DONE
        ST  CH
        S   EOT         // Compare with Ctrl-D (0x04)
        KNA             // Skip if != EOT
        B   DONE
        L   CH
WAITOUT KTO             // Wait for TTY output ready
        B   WAITOUT
        WTO             // Write AC[7:0] to TTY OUT
        B   BGN
DONE    HLT

CH      DC  0
EOT     DC  X"0004"
        END BGN
