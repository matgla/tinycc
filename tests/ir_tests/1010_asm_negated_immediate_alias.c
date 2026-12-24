/* docs/bugs/asm-negated-immediate-alias-rejected.md
 *
 * An immediate that only the complementary instruction can hold must be encoded
 * with that instruction.  Checked against arm-none-eabi-as -mcpu=cortex-m33,
 * which assembles every group-1 case below as the paired instruction;
 * armv8m-tcc stopped with "instruction cannot be encoded":
 *
 *   add r0,r1,#-4     -> sub.w  r0,r1,#4        mov r0,#-2            -> mvn.w r0,#1
 *   sub r0,r1,#-4     -> add.w  r0,r1,#4        mov r0,#0xffffff00    -> mvn.w r0,#0xff
 *   add r0,r1,#-200   -> sub.w  r0,r1,#200      mvn r0,#0xffffff00    -> mov.w r0,#0xff
 *   add sp,#-8        -> sub.w  sp,sp,#8        and r0,r1,#0xffffff00 -> bic.w r0,r1,#0xff
 *   add r3,sp,#-8     -> sub.w  r3,sp,#8        bic r0,r1,#0xffffff00 -> and.w r0,r1,#0xff
 *   cmp r0,#-5        -> cmn.w  r0,#5           orr r0,r1,#0xffffff00 -> orn   r0,r1,#0xff
 *   cmn r0,#-5        -> cmp.w  r0,#5           orn r0,r1,#0xffffff00 -> orr.w r0,r1,#0xff
 *   adds r0,r1,#-4    -> subs.w r0,r1,#4        adc r0,r1,#-2         -> sbc.w r0,r1,#1
 *   subs r0,r1,#-4    -> adds.w r0,r1,#4        sbc r0,r1,#-2         -> adc.w r0,r1,#1
 *
 * The transform that makes the pair compute the same value (and the same flags)
 * is negation for add/sub and cmp/cmn, and bitwise complement for adc/sbc (SBC
 * Rd,Rn,#imm is Rn - imm + C - 1 = Rn + ~imm + C, so ADC #V == SBC #~V),
 * mov/mvn, and/bic and orr/orn (whose immediate operand the encoding itself
 * complements: `orn r0,r1,#0xff` computes r1 | ~0xff, which is what
 * `orr r0,r1,#0xffffff00` means).  rsb, eor, tst and movw have no pair -- gas
 * refuses them too -- and stay refused (a runtime test cannot show a refusal).
 *
 * Group 2 is the shape that already worked and must keep working: an immediate
 * the written mnemonic can hold is still encoded with that mnemonic.
 */
#include <stdio.h>

/* The report's reproducer (out/addneg.c); only the host fallback the .expect is
 * written from is added. */
__attribute__((noinline)) static int f(int a)
{
  int r;
#ifdef __arm__
  __asm__ volatile("add %0, %1, #-4" : "=&r"(r) : "r"(a) : "r2", "r3", "cc");
#else
  r = a - 4;
#endif
  return r;
}

/* ── add/sub through the negated immediate ── */

__attribute__((noinline)) static int add_neg200(int a)
{
  int r;
#ifdef __arm__
  __asm__ volatile("add %0, %1, #-200" : "=&r"(r) : "r"(a) : "cc");
#else
  r = a - 200;
#endif
  return r;
}

__attribute__((noinline)) static int sub_neg(int a)
{
  int r;
#ifdef __arm__
  __asm__ volatile("sub %0, %1, #-4" : "=&r"(r) : "r"(a) : "cc");
#else
  r = a + 4;
#endif
  return r;
}

/* The SP form: `add sp, #-8` is `sub sp, #8`, so with the matching
 * `add sp, #8` SP ends where it started and the saved difference is 8. */
__attribute__((noinline)) static int sp_neg(int a)
{
  int r;
#ifdef __arm__
  int diff;
  __asm__ volatile("mov r2, sp\n\t"
                   "add sp, #-8\n\t"
                   "mov r3, sp\n\t"
                   "add sp, #8\n\t"
                   "sub %0, r2, r3"
                   : "=&r"(diff) : : "r2", "r3", "cc");
  r = a + diff;
#else
  r = a + 8;
#endif
  return r;
}

/* `add rd, sp, #-8` with Rd != SP: gas emits `sub.w rd, sp, #8`. */
__attribute__((noinline)) static int add_rd_neg_sp(int a)
{
  int r;
#ifdef __arm__
  int diff;
  __asm__ volatile("mov r2, sp\n\t" "add %0, r2, #-8\n\t" "sub %0, r2, %0" : "=&r"(diff) : : "r2", "cc");
  r = a + diff;
#else
  r = a + 8;
#endif
  return r;
}

/* adds/subs must keep setting the value and the flags of the mnemonic they are
 * written as: `adds r,a,#-4` has to match `subs r,a,#4` in both.  The carry is
 * read out with a `mov` (which leaves the flags alone) and an `adc`. */
static void adds_neg_flag(int a, unsigned *out, int *carry)
{
#ifdef __arm__
  int r, c;
  __asm__ volatile("adds %0, %2, #-4\n\t" /* %0 value, %1 carry, %2 = a */
                   "mov r2, #0\n\t"
                   "adc %1, r2, #0"
                   : "=&r"(r), "=&r"(c) : "r"(a) : "r2", "cc");
  *out = (unsigned) r;
  *carry = c;
#else
  *out = (unsigned) a - 4u;
  *carry = ((unsigned) a >= 4u) ? 1 : 0;
#endif
}

static void subs_pos_flag(int a, unsigned *out, int *carry)
{
#ifdef __arm__
  int r, c;
  __asm__ volatile("subs %0, %2, #4\n\t"
                   "mov r2, #0\n\t"
                   "adc %1, r2, #0"
                   : "=&r"(r), "=&r"(c) : "r"(a) : "r2", "cc");
  *out = (unsigned) r;
  *carry = c;
#else
  *out = (unsigned) a - 4u;
  *carry = ((unsigned) a >= 4u) ? 1 : 0;
#endif
}

/* cmp/cmn: `cmp r,#-5` leaves C = (a >= (unsigned)-5), `cmn r,#-5` leaves
 * C = (a >= 5): each is the carry of the subtraction/addition its pair encodes
 * as. */
static int cmp_neg_flag(int a)
{
#ifdef __arm__
  int c;
  __asm__ volatile("cmp %1, #-5\n\t"
                   "mov r2, #0\n\t"
                   "adc %0, r2, #0"
                   : "=&r"(c) : "r"(a) : "r2", "cc");
  return c;
#else
  return ((unsigned) a >= 0xfffffffbu) ? 1 : 0;
#endif
}

static int cmn_neg_flag(int a)
{
#ifdef __arm__
  int c;
  __asm__ volatile("cmn %1, #-5\n\t"
                   "mov r2, #0\n\t"
                   "adc %0, r2, #0"
                   : "=&r"(c) : "r"(a) : "r2", "cc");
  return c;
#else
  return ((unsigned) a >= 5u) ? 1 : 0;
#endif
}

/* ── mov/mvn, and/bic, orr/orn through the complemented immediate ── */

__attribute__((noinline)) static unsigned mov_neg(int a)
{
  unsigned r;
  (void)a;
#ifdef __arm__
  __asm__ volatile("mov %0, #-2" : "=&r"(r) : : "cc");
#else
  r = (unsigned) -2;
#endif
  return r;
}

__attribute__((noinline)) static unsigned mov_inv(int a)
{
  unsigned r;
  (void)a;
#ifdef __arm__
  __asm__ volatile("mov %0, #0xffffff00" : "=&r"(r) : : "cc");
#else
  r = 0xffffff00u;
#endif
  return r;
}

__attribute__((noinline)) static unsigned mvn_inv(int a)
{
  unsigned r;
  (void)a;
#ifdef __arm__
  __asm__ volatile("mvn %0, #0xffffff00" : "=&r"(r) : : "cc");
#else
  r = 0xffu;
#endif
  return r;
}

__attribute__((noinline)) static unsigned and_inv(int a)
{
  unsigned r;
#ifdef __arm__
  __asm__ volatile("and %0, %1, #0xffffff00" : "=&r"(r) : "r"(a) : "cc");
#else
  r = (unsigned) a & 0xffffff00u;
#endif
  return r;
}

__attribute__((noinline)) static unsigned bic_inv(int a)
{
  unsigned r;
#ifdef __arm__
  __asm__ volatile("bic %0, %1, #0xffffff00" : "=&r"(r) : "r"(a) : "cc");
#else
  r = (unsigned) a & ~0xffffff00u;
#endif
  return r;
}

__attribute__((noinline)) static unsigned orr_inv(int a)
{
  unsigned r;
#ifdef __arm__
  __asm__ volatile("orr %0, %1, #0xffffff00" : "=&r"(r) : "r"(a) : "cc");
#else
  r = (unsigned) a | 0xffffff00u;
#endif
  return r;
}

__attribute__((noinline)) static unsigned orn_inv(int a)
{
  unsigned r;
#ifdef __arm__
  __asm__ volatile("orn %0, %1, #0xffffff00" : "=&r"(r) : "r"(a) : "cc");
#else
  r = (unsigned) a | ~0xffffff00u;
#endif
  return r;
}

/* ── adc/sbc: the complemented immediate, with the carry in set both ways ── */

static void adc_neg(int a, unsigned *out)
{
#ifdef __arm__
  int r;
  __asm__ volatile("cmp %1, %1\n\t" /* C = 1 */
                   "adc %0, %1, #-2"
                   : "=&r"(r) : "r"(a) : "cc");
  *out = (unsigned) r;
#else
  *out = (unsigned) ((unsigned long long) (unsigned) a - 2ull + 1ull); /* + (-2) + C, C = 1 */
#endif
}

static void adc_neg_nc(int a, unsigned *out)
{
#ifdef __arm__
  int r;
  __asm__ volatile("mov r2, #0\n\t"
                   "subs r2, r2, #1\n\t" /* C = 0 */
                   "adc %0, %1, #-2"
                   : "=&r"(r) : "r"(a) : "r2", "cc");
  *out = (unsigned) r;
#else
  *out = (unsigned) ((unsigned long long) (unsigned) a - 2ull); /* + (-2) + C, C = 0 */
#endif
}

static void sbc_neg(int a, unsigned *out)
{
#ifdef __arm__
  int r;
  __asm__ volatile("cmp %1, %1\n\t" /* C = 1 */
                   "sbc %0, %1, #-2"
                   : "=&r"(r) : "r"(a) : "cc");
  *out = (unsigned) r;
#else
  *out = (unsigned) ((unsigned long long) (unsigned) a + 2ull); /* -(-2) + C - 1, C = 1 */
#endif
}

static void sbc_neg_nc(int a, unsigned *out)
{
#ifdef __arm__
  int r;
  __asm__ volatile("mov r2, #0\n\t"
                   "subs r2, r2, #1\n\t" /* C = 0 */
                   "sbc %0, %1, #-2"
                   : "=&r"(r) : "r"(a) : "r2", "cc");
  *out = (unsigned) r;
#else
  *out = (unsigned) ((unsigned long long) (unsigned) a + 1ull); /* -(-2) + C - 1, C = 0 */
#endif
}

/* ── group 2: already correct, must stay encoded as written ── */

__attribute__((noinline)) static int keep_add(int a)
{
  int r;
#ifdef __arm__
  __asm__ volatile("add %0, %1, #4" : "=&r"(r) : "r"(a) : "cc");
#else
  r = a + 4;
#endif
  return r;
}

/* -1 is itself a modified immediate: no pair must be tried for it. */
__attribute__((noinline)) static int keep_add_neg1(int a)
{
  int r;
#ifdef __arm__
  __asm__ volatile("add %0, %1, #-1" : "=&r"(r) : "r"(a) : "cc");
#else
  r = a - 1;
#endif
  return r;
}

__attribute__((noinline)) static int keep_sub(int a)
{
  int r;
#ifdef __arm__
  __asm__ volatile("sub %0, %1, #4" : "=&r"(r) : "r"(a) : "cc");
#else
  r = a - 4;
#endif
  return r;
}

__attribute__((noinline)) static unsigned keep_mov_mvn(int a)
{
  unsigned r;
  (void)a;
#ifdef __arm__
  __asm__ volatile("mov r2, #5\n\t" "mvn %0, r2" : "=&r"(r) : : "r2", "cc");
#else
  r = ~(unsigned) 5;
#endif
  return r;
}

__attribute__((noinline)) static unsigned keep_and_bic(int a)
{
  unsigned r;
#ifdef __arm__
  __asm__ volatile("and r2, %1, #0xff\n\t"
                   "bic r3, %1, #0xff\n\t"
                   "orr %0, r2, r3"
                   : "=&r"(r) : "r"(a) : "r2", "r3", "cc");
#else
  r = ((unsigned) a & 0xffu) | ((unsigned) a & ~0xffu);
#endif
  return r;
}

/* `orn rd, rn, #0xff` computes rn | ~0xff: the encoding complements it. */
__attribute__((noinline)) static unsigned keep_orn_imm(int a)
{
  unsigned r;
#ifdef __arm__
  __asm__ volatile("orn %0, %1, #0xff" : "=&r"(r) : "r"(a) : "cc");
#else
  r = (unsigned) a | ~0xffu;
#endif
  return r;
}

__attribute__((noinline)) static int keep_cmp_neg1_flag(int a)
{
#ifdef __arm__
  int c;
  __asm__ volatile("cmp %1, #-1\n\t"
                   "mov r2, #0\n\t"
                   "adc %0, r2, #0"
                   : "=&r"(c) : "r"(a) : "r2", "cc");
  return c;
#else
  return ((unsigned) a >= 0xffffffffu) ? 1 : 0;
#endif
}

__attribute__((noinline)) static int keep_rsb(int a)
{
  int r;
#ifdef __arm__
  __asm__ volatile("rsb %0, %1, #5" : "=&r"(r) : "r"(a) : "cc");
#else
  r = 5 - a;
#endif
  return r;
}

__attribute__((noinline)) static unsigned keep_eor(int a)
{
  unsigned r;
#ifdef __arm__
  __asm__ volatile("eor %0, %1, #0xff" : "=&r"(r) : "r"(a) : "cc");
#else
  r = (unsigned) a ^ 0xffu;
#endif
  return r;
}

int main(void)
{
  unsigned v1, v2, v3, v4, v5, v6, v7, v8;
  int c1, c2, c3, c4;

  printf("%d\n", f(10));
  printf("%d\n", add_neg200(1000));
  printf("%d\n", sub_neg(1000));
  printf("%d\n", sp_neg(0));
  printf("%d\n", add_rd_neg_sp(1000));

  adds_neg_flag(1000, &v1, &c1);
  subs_pos_flag(1000, &v2, &c2);
  adds_neg_flag(2, &v3, &c3);
  subs_pos_flag(2, &v4, &c4);
  printf("%u %d %u %d %u %d %u %d\n", v1, c1, v2, c2, v3, c3, v4, c4);

  /* cmp #V keeps C = (a >= V), cmn #V keeps C = carry of a + V */
  printf("%d %d %d %d\n", cmp_neg_flag(0xfffffffd), cmp_neg_flag(5), cmn_neg_flag(0xfffffffd), cmn_neg_flag(5));

  printf("%u %u %u\n", mov_neg(0), mov_inv(0), mvn_inv(0));

  v1 = and_inv(0x12345678);
  v2 = bic_inv(0x12345678);
  v3 = orr_inv(0x12345678);
  v4 = orn_inv(0x12345678);
  printf("%08x %08x %08x %08x\n", v1, v2, v3, v4);

  adc_neg(0x12345678, &v1);
  adc_neg_nc(0x12345678, &v2);
  adc_neg(1, &v3);
  adc_neg_nc(1, &v4);
  sbc_neg(0x12345678, &v5);
  sbc_neg_nc(0x12345678, &v6);
  sbc_neg(0, &v7);
  sbc_neg_nc(0, &v8);
  printf("%08x %08x %08x %08x %08x %08x %08x %08x\n", v1, v2, v3, v4, v5, v6, v7, v8);

  printf("%d %d %d\n", keep_add(1000), keep_add_neg1(1000), keep_sub(1000));
  printf("%u %08x %08x %d %d\n", keep_mov_mvn(0), keep_and_bic(0x12345678), keep_orn_imm(0x12345678),
         keep_cmp_neg1_flag(0xffffffff), keep_cmp_neg1_flag(7));
  printf("%d %08x\n", keep_rsb(3), keep_eor(0x12345678));
  return 0;
}
