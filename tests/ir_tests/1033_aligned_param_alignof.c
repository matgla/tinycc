#include <stdio.h>

struct S
{
  char a, b;
};

__attribute__((noinline)) static int f_reg(char p __attribute__((aligned(16))), char plain)
{
  return (int)__alignof__(p) * 100 + (int)__alignof__(plain);
}

__attribute__((noinline)) static int f_pre(__attribute__((aligned(32))) int q)
{
  return (int)__alignof__(q);
}

__attribute__((noinline)) static int f_stack(int a, int b, int c, int d,
                                             char stk __attribute__((aligned(16))),
                                             struct S s __attribute__((aligned(16))))
{
  return a + b + c + d + (int)__alignof__(stk) * 100 + (int)__alignof__(s);
}

int main(void)
{
  struct S s = {1, 2};
  printf("%d %d %d\n", f_reg(1, 2), f_pre(3), f_stack(0, 0, 0, 0, 4, s));
  return 0;
}
