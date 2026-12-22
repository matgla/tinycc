#include <stdio.h>
#ifdef __TINYC__
#pragma yasc
#endif

int g;

__attribute__((noinline)) static int f_int(int y)
{
  int v = 1;
#ifdef __TINYC__
  defer v = 100;
  return v = y;
#else
  int r = (v = y);
  v = 100;
  (void)v;
  return r;
#endif
}

__attribute__((noinline)) static int f_add(int y)
{
  int v = y;
#ifdef __TINYC__
  defer v = 100;
  return v += 1;
#else
  int r = (v += 1);
  v = 100;
  (void)v;
  return r;
#endif
}

__attribute__((noinline)) static long long f_ll(long long y)
{
  long long v = 1;
#ifdef __TINYC__
  defer v = 10000000000LL;
  return v = y;
#else
  long long r = (v = y);
  v = 10000000000LL;
  (void)v;
  return r;
#endif
}

__attribute__((noinline)) static double f_double(double y)
{
  double v = 1.5;
#ifdef __TINYC__
  defer v = 9.5;
  return v = y;
#else
  double r = (v = y);
  v = 9.5;
  (void)v;
  return r;
#endif
}

__attribute__((noinline)) static int f_schar(int y)
{
  signed char v = 1;
#ifdef __TINYC__
  defer v = 100;
  return v = y;
#else
  int r = (v = y);
  v = 100;
  (void)v;
  return r;
#endif
}

__attribute__((noinline)) static int f_plain(int y)
{
  int v = y;
#ifdef __TINYC__
  defer v = 100;
  return v;
#else
  int r = v;
  v = 100;
  (void)v;
  return r;
#endif
}

__attribute__((noinline)) static int f_preinc(int y)
{
  int v = y;
#ifdef __TINYC__
  defer v = 100;
  return ++v;
#else
  int r = (++v);
  v = 100;
  (void)v;
  return r;
#endif
}

__attribute__((noinline)) static int f_postinc(int y)
{
  int v = y;
#ifdef __TINYC__
  defer v = 100;
  return v++;
#else
  int r = (v++);
  v = 100;
  (void)v;
  return r;
#endif
}

__attribute__((noinline)) static int f_global(int y)
{
  g = 1;
#ifdef __TINYC__
  defer g = 100;
  return g = y;
#else
  int r = (g = y);
  g = 100;
  (void)g;
  return r;
#endif
}

static inline int f_inline(int v, int y)
{
#ifdef __TINYC__
  defer v = 1000;
  return v = y;
#else
  int r = (v = y);
  v = 1000;
  (void)v;
  return r;
#endif
}

int main(void)
{
  printf("int %d\n", f_int(4));
  printf("add %d\n", f_add(41));
  printf("ll %lld\n", f_ll(1234567890123LL));
  printf("double %.2f\n", f_double(2.25));
  printf("schar %d\n", f_schar(200));
  printf("plain %d\n", f_plain(7));
  printf("preinc %d\n", f_preinc(5));
  printf("postinc %d\n", f_postinc(6));
  printf("global %d\n", f_global(8));
  printf("inline %d\n", f_inline(1, 4));
  return 0;
}
