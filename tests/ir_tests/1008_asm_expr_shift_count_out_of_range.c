/* docs/bugs/asm-expr-shift-count-out-of-range.md:
 * asm_expr_prod does pe->v <<= e2.v / >>= e2.v on a uint64_t with an
 * unchecked count. A count >= 64 is UB in C; GAS warns "shift count out of
 * range" and yields 0. The report's reproducer (kept unchanged below) must
 * give 5, not 9 (1 << 66 taken mod 64). */
#include <stdio.h>

// expect: 5
// expect: 0
__attribute__((noinline)) int sh(int x)
{
  int r;
  __asm__("mov %0, #(1 << 66) + 5" : "=r"(r) : "r"(x));
  return r;
}

/* The >> case of the same report: GAS gives 0 for 16 >> 66. */
__attribute__((noinline)) int shr(int x)
{
  int r;
  __asm__("mov %0, #(16 >> 66)" : "=r"(r) : "r"(x));
  return r;
}

/* The boundary count 64: GAS yields 0 there too. */
__attribute__((noinline)) int sh64(int x)
{
  int r;
  __asm__("mov %0, #(1 << 64)" : "=r"(r) : "r"(x));
  return r;
}

/* A valid shift must keep working, so a too-broad fix shows up here. */
__attribute__((noinline)) int ok(int x)
{
  int r;
  __asm__("mov %0, #(1 << 3) + 1" : "=r"(r) : "r"(x));
  return r;
}

int main(void)
{
  printf("%d\n", sh(1));   /* GAS: (1 << 66) is 0, + 5 */
  printf("%d\n", shr(1));  /* GAS: 16 >> 66 is 0 */
  printf("%d\n", sh64(1)); /* GAS: 1 << 64 is 0 */
  printf("%d\n", ok(1));   /* 8 + 1 */
  printf("%d\n", 0);
  return 0;
}