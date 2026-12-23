#include <stdio.h>
#include <math.h>

extern int __isnanf(float x);

__attribute__((noinline)) int f_isnanf_deref(float *p, float *q)
{
  int a = __isnanf(*p);
  *q = 0.0f / 0.0f;
  int b = __isnanf(*p);
  return a == b;
}

__attribute__((noinline)) int f_isnan_deref(double *p, double *q)
{
  int a = isnan(*p);
  *q = 0.0 / 0.0;
  int b = isnan(*p);
  return a == b;
}

__attribute__((noinline)) int f_isnan_call(float *p, float *q)
{
  int a = isnan((double)*p);
  *q = 0.0f / 0.0f;
  int b = isnan((double)*p);
  return a == b;
}

__attribute__((noinline)) int f_direct_int(int *p, int *q)
{
  int a = *p;
  *q = 0;
  int b = *p;
  return a == b;
}

__attribute__((noinline)) int f_direct_float(float *p, float *q)
{
  int a = *p == 1.0f;
  *q = 0.0f;
  int b = *p == 1.0f;
  return a == b;
}

__attribute__((noinline)) int f_direct_double(double *p, double *q)
{
  int a = *p == 1.0;
  *q = 0.0;
  int b = *p == 1.0;
  return a == b;
}

int main(void)
{
  float f = 1.0f;
  double d = 1.0;
  float f2 = 1.0f;
  int i = 1;
  float fi = 1.0f;
  double di = 1.0;
  printf("%d\n", f_isnanf_deref(&f, &f));
  printf("%d\n", f_isnan_deref(&d, &d));
  printf("%d\n", f_isnan_call(&f2, &f2));
  printf("%d %d %d\n", f_direct_int(&i, &i), f_direct_float(&fi, &fi),
         f_direct_double(&di, &di));
  return 0;
}
