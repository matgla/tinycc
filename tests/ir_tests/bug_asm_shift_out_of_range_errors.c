/* The inline assembler must reject an immediate shift amount that does not
 * fit the encoding, as clang and gas do, instead of silently truncating it
 * into a different instruction.  docs/bugs/asm-shift-by-zero-encodes-shift-
 * by-32.md: the same missing range check that encoded `lsr #0` as `lsr #32`
 * also accepted `add.w r0,r1,r2,lsl #32` (as `add.w r0,r1,r2`) and
 * `ldr.w r0,[r1,r2,lsl #4]` (as `ldr.w r0,[r1,r2]`); both are invalid.
 * Each case is one fatal diagnostic: tcc_error stops the compile at the
 * first error by design, so there is no sentinel after it. */

#if defined ADD_LSL32
__asm__(".text\n"
        "add.w r0, r1, r2, lsl #32");
#elif defined LDR_LSL4
__asm__(".text\n"
        "ldr.w r0, [r1, r2, lsl #4]");
#endif

int main(void) { return 0; }
