/* docs/bugs/asm-shift-by-zero-encodes-shift-by-32.md:
 * GNU as and clang assemble `add r0, r1, r2, lsr #0` (also `asr #0`,
 * `ror #0`) as the unshifted `add r0, r1, r2`; tcc wrote the zero into the
 * shift fields, where it means shift by 32 (LSR/ASR) or RRX (ROR).
 * Cases 1-3 are the report's reproducer; the rest are the sibling shapes the
 * judge found (eor/sub), the cmp flag case, and neighbouring correct patterns
 * (non-zero shifts, lsl #0, mov lsr #0) the fix must keep working.
 * The #else branch computes the correct values so the host gcc can write the
 * .expect; under QEMU the tcc-built binary must print the same. */
#include <stdio.h>
#include <stdint.h>

#ifdef __arm__

#define SH(name, op, sh)                                                                                                 \
    __attribute__((noinline)) uint32_t name(uint32_t a, uint32_t b)                                                      \
    {                                                                                                                    \
        uint32_t r;                                                                                                      \
        __asm__ volatile(op " %0, %1, %2, " sh : "=r"(r) : "r"(a), "r"(b));                                              \
        return r;                                                                                                        \
    }

SH(add_lsr0, "add", "lsr #0")
SH(add_asr0, "add", "asr #0")
SH(add_ror0, "add", "ror #0")
SH(add_lsl0, "add", "lsl #0")
SH(add_lsr4, "add", "lsr #4")
SH(add_ror7, "add", "ror #7")
SH(eor_lsr0, "eor", "lsr #0")
SH(eor_ror0, "eor", "ror #0")
SH(sub_ror0, "sub", "ror #0")

/* cmp with a #0 right shift: the carry flag must see the unshifted b.
 * adc r, a, a = a + a + C; with a < b the correct C is 0, the buggy
 * `lsr #32` (operand 0) makes it 1. */
__attribute__((noinline)) uint32_t cmp_lsr0(uint32_t a, uint32_t b)
{
    uint32_t r;
    __asm__ volatile("cmp %1, %2, lsr #0\n\t"
                     "adcs %0, %1, %1"
                     : "=r"(r)
                     : "r"(a), "r"(b));
    return r;
}

/* mov already normalised its shift (th_mov_reg): keep it working. */
__attribute__((noinline)) uint32_t mov_lsr0(uint32_t a)
{
    uint32_t r;
    __asm__ volatile("mov %0, %1, lsr #0" : "=r"(r) : "r"(a));
    return r;
}

#else

static uint32_t add_lsr0(uint32_t a, uint32_t b) { return a + b; }
static uint32_t add_asr0(uint32_t a, uint32_t b) { return a + b; }
static uint32_t add_ror0(uint32_t a, uint32_t b) { return a + b; }
static uint32_t add_lsl0(uint32_t a, uint32_t b) { return a + b; }
static uint32_t add_lsr4(uint32_t a, uint32_t b) { return a + (b >> 4); }
static uint32_t add_ror7(uint32_t a, uint32_t b) { return a + ((b >> 7) | (b << 25)); }
static uint32_t eor_lsr0(uint32_t a, uint32_t b) { return a ^ b; }
static uint32_t eor_ror0(uint32_t a, uint32_t b) { return a ^ b; }
static uint32_t sub_ror0(uint32_t a, uint32_t b) { return a - b; }
static uint32_t cmp_lsr0(uint32_t a, uint32_t b) { return a + a + (a >= b ? 1u : 0u); }
static uint32_t mov_lsr0(uint32_t a) { return a; }

#endif

int main(void)
{
    uint32_t a = 0x89abcdf1u, b = 0xf6e5d4c3u;
    printf("%08x\n", add_lsr0(a, b));
    printf("%08x\n", add_asr0(a, b));
    printf("%08x\n", add_ror0(a, b));
    printf("%08x\n", add_lsl0(a, b));
    printf("%08x\n", add_lsr4(a, b));
    printf("%08x\n", add_ror7(a, b));
    printf("%08x\n", eor_lsr0(a, b));
    printf("%08x\n", eor_ror0(a, b));
    printf("%08x\n", sub_ror0(a, b));
    printf("%08x\n", cmp_lsr0(a, b));
    printf("%08x\n", mov_lsr0(a));
    return 0;
}
