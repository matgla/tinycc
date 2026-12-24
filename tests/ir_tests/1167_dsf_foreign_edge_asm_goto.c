#include <stdio.h>

#ifdef __arm__
#define DSF_JMP "b.w %l0"
#else
#define DSF_JMP "jmp %l0"
#endif

/* The report's shape: an asm goto to the merge load bypasses both arms. */
__attribute__((noinline)) int dsf_asm_goto_skip(int g, int c, int *a)
{
  if (g)
    asm goto(DSF_JMP : : : : skip);
  if (c)
  {
    a[1] = 42;
  }
  else
  {
    a[1] = 42;
  }
skip:
  return a[1];
}

/* Neighbour: an asm goto to the else arm's first store still stores. */
__attribute__((noinline)) int dsf_asm_goto_else_arm(int g, int c, int *a)
{
  if (g)
    asm goto(DSF_JMP : : : : else_arm);
  if (c)
  {
    a[1] = 42;
  }
  else
  {
  else_arm:
    a[1] = 42;
  }
  return a[1];
}

/* Neighbour: an asm goto to the then arm's first store still stores. */
__attribute__((noinline)) int dsf_asm_goto_then_arm(int g, int c, int *a)
{
  if (g)
    asm goto(DSF_JMP : : : : then_arm);
  if (c)
  {
  then_arm:
    a[1] = 42;
  }
  else
  {
    a[1] = 42;
  }
  return a[1];
}

/* An asm goto to just past the then store also bypasses that store. */
__attribute__((noinline)) int dsf_asm_goto_after_then_store(int g, int c, int *a)
{
  if (g)
    asm goto(DSF_JMP : : : : after_store);
  if (c)
  {
    a[1] = 42;
  after_store:
    ;
  }
  else
  {
    a[1] = 42;
  }
  return a[1];
}

/* Neighbour: the same diamond with no asm goto at all. */
__attribute__((noinline)) int dsf_plain_diamond(int c, int *a)
{
  if (c)
  {
    a[1] = 42;
  }
  else
  {
    a[1] = 42;
  }
  return a[1];
}

/* Neighbour: different constants per arm, asm goto to the merge load. */
__attribute__((noinline)) int dsf_asm_goto_skip_diff(int g, int c, int *a)
{
  if (g)
    asm goto(DSF_JMP : : : : skip);
  if (c)
  {
    a[1] = 42;
  }
  else
  {
    a[1] = 9;
  }
skip:
  return a[1];
}

int main(void)
{
  int a[4] = {0, 7, 0, 0};
  int r1, r2, r3, r4, r5, r6, r7, r8, r9, r10, r11, r12, r13, r14, r15;

  a[1] = 7;
  r1 = dsf_asm_goto_skip(1, 0, a);
  a[1] = 7;
  r2 = dsf_asm_goto_skip(0, 0, a);
  a[1] = 7;
  r3 = dsf_asm_goto_skip(1, 1, a);
  a[1] = 7;
  r4 = dsf_asm_goto_else_arm(1, 0, a);
  a[1] = 7;
  r5 = dsf_asm_goto_else_arm(0, 1, a);
  a[1] = 7;
  r6 = dsf_asm_goto_then_arm(1, 0, a);
  a[1] = 7;
  r7 = dsf_asm_goto_after_then_store(1, 0, a);
  a[1] = 7;
  r8 = dsf_asm_goto_after_then_store(0, 0, a);
  a[1] = 7;
  r9 = dsf_plain_diamond(0, a);
  a[1] = 7;
  r10 = dsf_plain_diamond(1, a);
  a[1] = 7;
  r11 = dsf_asm_goto_skip_diff(1, 0, a);
  a[1] = 7;
  r12 = dsf_asm_goto_skip_diff(0, 1, a);
  a[1] = 7;
  r13 = dsf_asm_goto_skip_diff(0, 0, a);
  a[1] = 7;
  r14 = dsf_asm_goto_else_arm(0, 0, a);
  a[1] = 7;
  r15 = dsf_asm_goto_then_arm(0, 1, a);

  printf("%d %d %d %d %d\n", r1, r2, r3, r4, r5);
  printf("%d %d %d %d %d\n", r6, r7, r8, r9, r10);
  printf("%d %d %d %d %d\n", r11, r12, r13, r14, r15);
  return 0;
}
