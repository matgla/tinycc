#include <stdio.h>

static int *px;
static long long *px64;
static unsigned short *pus;
static unsigned char *puc;
static double *pd;

__attribute__((noinline)) static int bp(void)
{
  *px = 99;
  return 100;
}

__attribute__((noinline)) static long long bq(void)
{
  *px = 99;
  return 100;
}

__attribute__((noinline)) static long long bq64(void)
{
  *px64 = 999LL;
  return 1000LL;
}

__attribute__((noinline)) static int b_short(void)
{
  *pus = 0x1234;
  return 10;
}

__attribute__((noinline)) static int b_uchar(void)
{
  *puc = 77;
  return 10;
}

__attribute__((noinline)) static double b_dbl(void)
{
  *pd = 99.0;
  return 10.0;
}

__attribute__((noinline)) static void show(int a, int b)
{
  printf("t4: %d %d\n", a, b);
}

__attribute__((noinline)) static int t3(int n)
{
  int x = 0;
  px = &x;
  return (x = n) + bp();
}

__attribute__((noinline)) static void t4(int n)
{
  int x = 0;
  px = &x;
  show((x = n), bp());
}

__attribute__((noinline)) static long long t6(int n)
{
  int x = 0;
  px = &x;
  return (x = n) + bq();
}

__attribute__((noinline)) static long long t_ll(long long n)
{
  long long x = 0;
  px64 = &x;
  return (x = n) + bq64();
}

__attribute__((noinline)) static int t_compound(int n)
{
  int x = 10;
  px = &x;
  return (x += n) + bp();
}

__attribute__((noinline)) static int t_chained(int n)
{
  int a = 0, b = 0;
  px = &b;
  return (a = (b = n)) + bp() + (a - n);
}

__attribute__((noinline)) static int t_narrow(void)
{
  unsigned short us = 0;
  unsigned char uc = 0;
  pus = &us;
  puc = &uc;
  int r1 = (us = 0x10005u) + b_short();
  int r2 = (uc = 0x105u) + b_uchar();
  return r1 * 100 + r2;
}

__attribute__((noinline)) static int t_dbl(void)
{
  double d = 0.0;
  pd = &d;
  double s = (d = 2.5) + b_dbl();
  return (int)(s * 2.0);
}

int main(void)
{
  printf("t3: %d\n", t3(1));
  t4(1);
  printf("t6: %lld\n", t6(1));
  printf("ll: %lld\n", t_ll(5LL));
  printf("comp: %d\n", t_compound(5));
  printf("chain: %d\n", t_chained(7));
  printf("narrow: %d\n", t_narrow());
  printf("dbl: %d\n", t_dbl());
  return 0;
}
