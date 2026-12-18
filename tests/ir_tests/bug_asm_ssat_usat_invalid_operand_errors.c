/* The inline assembler must reject ssat/usat operands that do not fit the
 * encoding, as gas does, instead of wrapping them into another valid
 * instruction (docs/bugs/asm-ssat-usat-operand-range-unchecked.md): the
 * saturation immediate (ssat #1..#32, usat #0..#31), the shift amount
 * (lsl #0..#31, asr #1..#31) and SP/PC as a register operand.  Each case is
 * one fatal diagnostic. */

#if defined SSAT_IMM0
__asm__(".text\n"
        "ssat r0, #0, r1");
#elif defined SSAT_IMM33
__asm__(".text\n"
        "ssat r0, #33, r1");
#elif defined USAT_IMM32
__asm__(".text\n"
        "usat r0, #32, r1");
#elif defined SSAT_ASR32
__asm__(".text\n"
        "ssat r0, #8, r1, asr #32");
#elif defined USAT_LSL40
__asm__(".text\n"
        "usat r0, #4, r1, lsl #40");
#elif defined SSAT_SP
__asm__(".text\n"
        "ssat r0, #8, sp");
#elif defined SSAT_PC
__asm__(".text\n"
        "ssat r0, #8, pc");
#endif

int main(void) { return 0; }
