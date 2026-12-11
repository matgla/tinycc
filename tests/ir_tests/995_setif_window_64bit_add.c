#include <stdio.h>

/* setif_window_fuse must not leave a 64-bit ADD or SUB inside its window:
 * that lowering necessarily goes through ADDS/ADC or SUBS/SBC (the carry
 * has to reach the high word), clobbering the flags the fused JUMPIF then
 * reads — they become the add's, not the CMP's, and the branch goes the
 * wrong way. */

__attribute__((noinline)) int f_add(int a, int b, long long c, long long d)
{
  int t = a < b;
  long long q = c + d;          /* stays in the window */
  if (t)
    return (int)(q >> 40) + 1000;
  return (int)(q >> 40) + 2000;
}

__attribute__((noinline)) int f_sub(int a, int b, long long c, long long d)
{
  int t = a >= b;
  long long q = c - d;
  if (t)
    return (int)(q >> 40) + 1000;
  return (int)(q >> 40) + 2000;
}

/* The same with an immediate operand (w16 of the report): the dest is still
 * 64-bit, so the lowering still goes through the carry flags. */
__attribute__((noinline)) int f_add_imm(int a, int b, long long c)
{
  int t = a < b;
  long long q = c + 7LL;
  if (t)
    return (int)(q >> 40) + 1000;
  return (int)(q >> 40) + 2000;
}

/* A 32-bit ADD in the window is flag-safe (the backend keeps the flags live
 * across it), so fusion there stays correct — the fix must not lose it. */
__attribute__((noinline)) int f_add32(int a, int b, int c, int d)
{
  int t = a < b;
  int q = c + d;
  if (t)
    return q + 1000;
  return q + 2000;
}

/* A 64-bit AND in the window has no carry path either: also flag-safe. */
__attribute__((noinline)) int f_and64(int a, int b, long long c, long long d)
{
  int t = a < b;
  long long q = c & d;
  if (t)
    return (int)(q >> 40) + 1000;
  return (int)(q >> 40) + 2000;
}

int main(void)
{
  printf("%d\n", f_add(1, 2, 0x1234567890LL, 0x0fedcba98LL));
  printf("%d\n", f_add(3, 2, 0x1234567890LL, 0x0fedcba98LL));
  printf("%d\n", f_add(-5, 5, 0x1234567890LL, 0x0fedcba98LL));
  printf("%d\n", f_add(5, -5, 0x1234567890LL, 0x0fedcba98LL));
  printf("%d\n", f_sub(1, 2, 0x1234567890LL, 0x0fedcba98LL));
  printf("%d\n", f_sub(3, 2, 0x1234567890LL, 0x0fedcba98LL));
  printf("%d\n", f_sub(-5, 5, 0x1234567890LL, 0x0fedcba98LL));
  printf("%d\n", f_sub(5, -5, 0x1234567890LL, 0x0fedcba98LL));
  printf("%d\n", f_add_imm(1, 2, 0x1234567890LL));
  printf("%d\n", f_add_imm(3, 2, 0x1234567890LL));
  printf("%d\n", f_add32(1, 2, 10, 20));
  printf("%d\n", f_add32(3, 2, 10, 20));
  printf("%d\n", f_and64(1, 2, 0x1234567890LL, 0x0fedcba98LL));
  printf("%d\n", f_and64(3, 2, 0x1234567890LL, 0x0fedcba98LL));
  return 0;
}