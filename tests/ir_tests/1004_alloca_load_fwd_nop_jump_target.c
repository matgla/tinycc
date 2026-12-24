#include <stdio.h>

/* docs/bugs/alloca-load-fwd-nop-jump-target.md:
 * alloca_load_fwd skips the NOPs between the SP_SAVE and the LOAD without
 * checking their is_jump_target.  dead_vla_struct NOPs the instruction the
 * `lab` label sits on, so `goto lab` enters the middle of the SP_SAVE/LOAD
 * pair; the pass still folds the slot into the vreg, and the second visit to
 * `lab` sees the stale value of `pa` instead of `a`.  Correct answer: 2. */
__attribute__((noinline)) int f(int n, int c)
{
  int x = 5;
  int *pa = 0;
  int r = 0, k = 0;
  int dead[n];
  int a[n];
  {
lab:
    (void)(c + 1);
    pa = a;
    r += (pa == &x) ? 100 : 1;
    if (k == 0) {
      k = 1;
      pa = &x;
      goto lab;
    }
  }
  return r;
}

/* Neighbouring case: same SP_SAVE/LOAD pattern with no control flow entering
 * between them.  alloca_load_fwd may still fold it; the result must stay 1. */
__attribute__((noinline)) int g(int n)
{
  int *pa = 0;
  int s = 0;
  int a[n];
  for (int i = 0; i < n; i++) {
    pa = a;
    s += (i == 0) ? (pa == a) : 0;
  }
  return s;
}

int main(void)
{
  printf("%d %d\n", f(4, 0), g(4));
  return 0;
}