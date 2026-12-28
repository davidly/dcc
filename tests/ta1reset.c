/* Exercise the Apple-1 emulator's pending reset at its I/O dispatch point. */
#define main apple1_main
#include "a1.c"
#undef main

int main(void)
{
    int s, i;
    m_0000[0x200] = 0xad; /* LDA $D012 avoids polling the keyboard */
    m_0000[0x201] = 0x12;
    m_0000[0x202] = 0xd0;
    m_0000[0x203] = OP_HALT;
    m_0000[0x1234] = OP_HALT;
    for (s = 0; s < 256; ++s)
    {
        cpu.sp = s;
        cpu.pc = 0x200;
        cpu.a = 5;
        cpu.x = 6;
        cpu.y = 7;
        cpu.fInterruptDisable = s & 1;
        cpu.fNegative = (s & 2) != 0;
        cpu.fOverflow = (s & 4) != 0;
        cpu.fDecimal = (s & 8) != 0;
        cpu.fZero = (s & 16) != 0;
        cpu.fCarry = (s & 32) != 0;
        for (i = 0; i < 256; ++i)
            m_0000[0x100 + i] = i ^ s;
        m_ff00[0xfc] = 0x34;
        m_ff00[0xfd] = 0x12;
        soft_reset();
        emulate();
        if (cpu.pc != 0x1234 || cpu.sp != (uint8_t)(s - 3) || !cpu.fInterruptDisable ||
            cpu.a != 5 || cpu.x != 6 || cpu.y != 7 ||
            cpu.fNegative != ((s & 2) != 0) || cpu.fOverflow != ((s & 4) != 0) ||
            cpu.fDecimal != ((s & 8) != 0) || cpu.fZero != ((s & 16) != 0) ||
            cpu.fCarry != ((s & 32) != 0))
            return 1;
        for (i = 0; i < 256; ++i)
            if (m_0000[0x100 + i] != (i ^ s)) return 1;
    }
    printf("256 Apple-1 soft resets passed\n");
    return 0;
}
