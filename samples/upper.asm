// HITAC 10 ASCII Lowercase-to-Uppercase Stdio Filter
// Example: echo "Hello, Hitac 10!" | h10run --tty-eof 04 samples/upper.bin
//       or echo "Hello, Hitac 10!" | h10run --tty-eof-halt samples/upper.bin
        ORG X"0200"
BGN     STI
WAITIN  KTI
        B   WAITIN
        RTI ,C
        KNA             // NUL -> HLT
        B   DONE
        ST  CH
        S   EOT         // Ctrl-D (0x04) -> HLT
        KNA
        B   DONE

        // Check 'a' (0x61) <= CH <= 'z' (0x7A)
        L   CH
        S   C_A         // AC = CH - 'a'
        KPA             // Skip if >= 0
        B   EMIT
        L   C_Z
        S   CH          // AC = 'z' - CH
        KPA             // Skip if >= 0
        B   EMIT
        L   CH
        S   DIFF        // Convert to uppercase (-0x20)
        ST  CH

EMIT    L   CH
WAITOUT KTO
        B   WAITOUT
        WTO
        B   BGN
DONE    HLT

CH      DC  0
EOT     DC  X"0004"
C_A     DC  'a'
C_Z     DC  'z'
DIFF    DC  32
        END BGN
