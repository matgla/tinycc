/* bitfield_unit_narrow: bfun_fits_in_width() took `x >> 24` of a 64-bit source
 * for a byte-sized value.  A logical right shift keeps (source width - k) bits,
 * so a 64-bit source shifted by 24 still carries 40 bits above the unit; the
 * pass dropped them by storing only the low byte/halfword of the merged word.
 * docs/bugs/bitfield-unit-narrow-64bit-shift-taken-as-byte.md */
#include <stdio.h>

unsigned g  = 0x11000044u;
unsigned g2 = 0x11000044u;
unsigned g3 = 0x11000044u;
unsigned g4 = 0x11000044u;

/* Byte form of the report's reproducer: (unsigned)(v >> 24) of a 64-bit v has
 * 40 significant bits before the cast; only the low 8 survive the cast, but the
 * pass believed the pre-cast shift result already fit a byte. */
__attribute__((noinline)) void k(unsigned long long v)
{
    g = (g & ~255u) | ((unsigned)(v >> 24) | ((g << 24) >> 24));
}

/* Halfword form of the report's reproducer. */
__attribute__((noinline)) void h(unsigned long long v)
{
    g2 = (g2 & ~0xffffu) | ((unsigned)(v >> 20) ^ ((g2 << 16) >> 16));
}

/* Neighbour the fix must keep: a 32-bit source shifted by 24 really is a byte,
 * so the narrowing must still fire here (and stay correct). */
__attribute__((noinline)) void keep32(unsigned x)
{
    g3 = (g3 & ~255u) | ((unsigned)(x >> 24) | ((g3 << 24) >> 24));
}

/* Neighbour the fix must keep: a 64-bit source shifted by 60 keeps 4 bits
 * (0xA here), so it does fit a byte; the bound is on the source width, not a
 * blanket refusal of 64-bit sources. */
__attribute__((noinline)) void keep64(unsigned long long v)
{
    g4 = (g4 & ~255u) | ((unsigned)(v >> 60) | ((g4 << 24) >> 24));
}

int main(void)
{
    k(0x12345678000000ull);
    h(0x12345678000000ull);
    keep32(0x12345678u);
    keep64(0xABCD000000000000ull);
    printf("%08x %08x %08x %08x\n", g, g2, g3, g4);
    return 0;
}