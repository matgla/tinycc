/* A constant real times a constant _Complex with an infinite part must
 * multiply component-wise (2 * (1 + inf i) = 2 + inf i), not convert the
 * real operand to (2, 0) and use the four-product formula, where 0 * inf
 * folds the real part to NaN.  A complex*complex product with a zero
 * imaginary part keeps the four-product result (NaN), as at run time. */
#include <stdio.h>

static double _Complex s_init = 2.0 * __builtin_complex(1.0, __builtin_inf());

__attribute__((noinline)) double _Complex mul(double _Complex a, double _Complex b) { return a * b; }

static void show(const char *name, double re, double im)
{
  printf("%s ", name);
  if (re != re)
    printf("nan");
  else if (re > 1e308)
    printf("+inf");
  else if (re < -1e308)
    printf("-inf");
  else
    printf("%f", re);
  printf(" ");
  if (im != im)
    printf("nan");
  else if (im > 1e308)
    printf("+inf");
  else if (im < -1e308)
    printf("-inf");
  else
    printf("%f", im);
  printf("\n");
}

int main(void)
{
  double _Complex c1 = 2.0 * __builtin_complex(1.0, __builtin_inf());
  double _Complex c2 = __builtin_complex(1.0, __builtin_inf()) * 2.0;
  double _Complex c3 = -2.0 * __builtin_complex(1.0, __builtin_inf());
  double _Complex c4 = 0.0 * __builtin_complex(1.0, __builtin_inf());
  float _Complex f1 = 2.0f * __builtin_complex(1.0f, __builtin_inff());
  double _Complex r = mul(__builtin_complex(2.0, 0.0), __builtin_complex(1.0, __builtin_inf()));
  double _Complex finite = 2.0 * __builtin_complex(3.0, -1.5);

  show("lhs", __real__ c1, __imag__ c1);
  show("rhs", __real__ c2, __imag__ c2);
  show("neg", __real__ c3, __imag__ c3);
  show("zero", __real__ c4, __imag__ c4);
  show("float", (double)__real__ f1, (double)__imag__ f1);
  show("static", __real__ s_init, __imag__ s_init);
  show("cplx_cplx", __real__ r, __imag__ r);
  show("finite", __real__ finite, __imag__ finite);
  return 0;
}
