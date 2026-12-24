/* docs/bugs/asm-backward-adr-ldr-label-addend-dropped.md:
 * a backward PC-relative literal reference `5b + N` must address label+N,
 * not the label itself. The second function keeps the shapes that were
 * already correct (backward without addend, forward references). */
#include <stdio.h>

/* Report's reproducer: 5b + 4 is the word 22, 5b + 8 the word 33. */
__attribute__((noinline)) unsigned f_back(int a)
{
  unsigned r, u;
#ifdef __arm__
  __asm__ volatile("b 6f\n\t"
                   ".balign 4\n"
                   "5:\n\t"
                   ".word 11, 22, 33, 44\n"
                   "6:\n\t"
                   "ldr.w %0, 5b + 4\n\t"
                   "adr.w %1, 5b + 8\n\t"
                   "ldr %1, [%1]\n"
                   : "=&r"(r), "=&r"(u));
#else
  r = 22; u = 33;
#endif
  return r + u * 100 + a;
}

/* Backward references without addend and forward references: correct
 * before the fix and after it. */
__attribute__((noinline)) unsigned f_plain(int a)
{
  unsigned r, u, v, w;
#ifdef __arm__
  __asm__ volatile("b 8f\n\t"
                   ".balign 4\n"
                   "7:\n\t"
                   ".word 100, 200\n"
                   "8:\n\t"
                   "ldr %0, 7b\n\t"       /* word at 7: = 100 */
                   "adr %1, 7b\n\t"       /* address of that word */
                   "ldr %1, [%1]\n"       /* 100 */
                   "ldr %2, 9f\n\t"       /* forward literal = 300 */
                   "ldr %3, 9f + 4\n\t"   /* forward literal + addend = 400 */
                   "b 10f\n"              /* skip over the literal pool */
                   ".balign 4\n"
                   "9:\n\t"
                   ".word 300, 400\n"
                   "10:\n"
                   : "=&r"(r), "=&r"(u), "=&r"(v), "=&r"(w));
#else
  r = 100; u = 100; v = 300; w = 400;
#endif
  return r + u + v + w + a;
}

int main(void)
{
  printf("%u %u\n", f_back(0), f_plain(0));
  return 0;
}