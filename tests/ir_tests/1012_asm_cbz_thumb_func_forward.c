#include <stdio.h>

/* docs/bugs/asm-cbz-to-forward-thumb-function-rejected.md:
   cbz/cbnz to a forward label typed as a Thumb function must link:
   the linker must not treat the symbol's Thumb bit as a branch offset. */

__attribute__((noinline)) int f(int a)
{
  int r;
#ifdef __arm__
  __asm__ volatile("movs %0, #1\n\t"
                   "cbz %1, cbz_target\n\t"
                   "adds %0, %0, #1\n\t"
                   ".thumb_func\n\t"
                   ".type cbz_target, %%function\n"
                   "cbz_target:\n\t"
                   "adds %0, %0, #10"
                   : "=&l"(r) : "l"(a) : "cc");
#else
  r = a ? 12 : 11;
#endif
  return r;
}

/* Same shape through cbnz: same R_ARM_THM_JUMP6 relocation. */
__attribute__((noinline)) int g(int a)
{
  int r;
#ifdef __arm__
  __asm__ volatile("movs %0, #1\n\t"
                   "cbnz %1, cbnz_target\n\t"
                   "adds %0, %0, #2\n\t"
                   ".thumb_func\n\t"
                   ".type cbnz_target, %%function\n"
                   "cbnz_target:\n\t"
                   "adds %0, %0, #20"
                   : "=&l"(r) : "l"(a) : "cc");
#else
  r = a ? 21 : 23;
#endif
  return r;
}

int main(void)
{
  printf("%d\n", f(0));
  printf("%d\n", f(1));
  printf("%d\n", g(0));
  printf("%d\n", g(1));
  return 0;
}