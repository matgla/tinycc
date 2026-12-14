/* `fabs((double)f)` with a double result: ssa:narrow calls fabsf and
 * converts after the call, inserting an instruction.  The SSA CFG was left
 * at the old positions, so the next block's first instruction counted as
 * the call's block: ssa:branch deleted a conditional jump and phi_opt moved
 * a phi's def into the join block (x86_64 -O1/-O2; MiBench lame, typeset,
 * ghostscript). */
#include <math.h>
#include <stdio.h>

double ecb_of(double tbb, float a, float b, int first)
{
  double ecb = 0.0;
  if (first)
  {
    double den = a + fabs(b);
    if (den != 0)
      ecb = 1.0;
  }
  return tbb + ecb;
}

typedef struct
{
  int b, bf, f;
} C;

void rot(C *x, int u, int v, float cs, float sn, C *y)
{
  if (fabs(cs) < 1e-6)
    (x->b = 8388607, x->bf = 8388607, x->f = 8388607);
  else
    (x->b = (8388607 < (y->b - u * sn) / cs ? 8388607 : (y->b - u * sn) / cs),
     x->bf = (8388607 < (y->bf - u * sn - v * sn) / cs ? 8388607 : (y->bf - u * sn - v * sn) / cs),
     x->f = (8388607 < (y->f - v * sn) / cs ? 8388607 : (y->f - v * sn) / cs));
}

double pick(float a, float b, int k)
{
  double r = 2.0;
  for (int i = 0; i < k; i++)
  {
    double m = fabs(a) + fabs(b);
    if (m > 3.0)
      r += m;
    else
      r -= 0.25;
  }
  return r;
}

int main(void)
{
  C y = {100, 50, 25}, x = {1, 2, 3};
  printf("%g %g %g\n", ecb_of(0.5, 1, 1, 1), ecb_of(0.5, 1, -1, 1), ecb_of(0.5, 1, 1, 0));
  printf("%g\n", ecb_of(0.25, 0.5f, -0.5f, 1));
  rot(&x, 0, 0, 1.0f, 0.0f, &y);
  printf("%d %d %d\n", x.b, x.bf, x.f);
  rot(&x, 0, 0, 0.0f, 1.0f, &y);
  printf("%d %d %d\n", x.b, x.bf, x.f);
  printf("%g %g\n", pick(1.5f, -2.0f, 3), pick(-0.5f, 1.0f, 4));
  return 0;
}
