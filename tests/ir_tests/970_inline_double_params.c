/* Functions taking and returning double, prototyped and K&R, inlined into
 * loops (x86_64 auto-inlines them: a double is one xmm register there).  A
 * K&R definition's float argument arrives promoted to double and a float
 * parameter converts back on entry (C11 6.9.1p10). */
#include <stdio.h>

typedef struct
{
  float a, b, c, p1, p2;
} R;

static float res_kr(r, input) R *r;
double input;
{
  float x = r->a * input + r->b * r->p1 + r->c * r->p2;
  r->p2 = r->p1;
  r->p1 = x;
  return x;
}

static double scale_kr(x, k) double x;
float k;
{
  return x * k;
}

static double mix(double a, double b, int w) { return (a * w + b * (8 - w)) / 8.0; }

static double half(double x) { return x / 2; }

float run(R *r, const float *in, int n)
{
  float s = 0;
  for (int i = 0; i < n; i++)
    s += res_kr(r, in[i]);
  return s;
}

double run2(const double *v, int n)
{
  double s = 0;
  for (int i = 0; i < n; i++)
    s += mix(v[i], half(v[n - 1 - i]), i & 7) + scale_kr(v[i], 0.1f + i);
  return s;
}

int main(void)
{
  R r = {0.5f, 0.25f, -0.125f, 0, 0};
  float in[8] = {1, 2, 3, 4, -1, -2, 0.5f, 8};
  double v[6] = {1.5, -2.25, 3.0, 1e10, -7.0, 0.125};
  printf("%.6f\n", run(&r, in, 8));
  printf("%.6f %.6f\n", r.p1, r.p2);
  printf("%.6f\n", run2(v, 6));
  printf("%.6f %.6f\n", scale_kr(3.0f, 2.5), half(mix(1, 2, 3)));
  return 0;
}
