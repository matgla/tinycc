#include <stdio.h>

struct T {
  _Complex double c[6];
};

__attribute__((noinline)) void f_double(long long a, long long b, double *o)
{
  struct T t;
  t.c[0] = (_Complex long long)a;
  t.c[1] = (_Complex long long)b;
  o[0] = __real__ t.c[0];
  o[1] = __real__ t.c[1];
}

struct TF {
  _Complex float c[12];
};

__attribute__((noinline)) void f_float(long long a, long long b, float *o)
{
  struct TF t;
  t.c[0] = (_Complex long long)a;
  t.c[1] = (_Complex long long)b;
  o[0] = (float)__real__ t.c[0];
  o[1] = (float)__real__ t.c[1];
}

int main(void)
{
  double od[2];
  float of[2];
  f_double(1, 2, od);
  f_float(3, 4, of);
  printf("%d %d %d %d\n", (int)od[0], (int)od[1], (int)of[0], (int)of[1]);
  return 0;
}
