/* Unary - / + on _Complex signed/unsigned char/short must keep the operand's
 * complex type: sizeof stays 2*elem and each part wraps in the element type.
 * tcc computed 0 - z / 0 + z with an int zero, so the result was _Complex int
 * (sizeof 8, and -(-128) did not wrap). ~z (conjugate) is already right. */
#include <stdio.h>

__attribute__((noinline)) void f(_Complex signed char c)
{
  printf("%d %d %d\n", (int)sizeof(c), (int)sizeof(-c), (int)sizeof(+c));
  printf("%d %d\n", (int)__real__(-c), (int)__imag__(-c));
}

int main(void)
{
  _Complex signed char c = -128 + 2i;
  f(c);

  /* -_Complex unsigned char: the parts wrap in unsigned char (1+2i -> 255 254) */
  _Complex unsigned char u = 1 + 2i;
  printf("%d %d %d %d\n",
         (int)sizeof(-u), (int)sizeof(+u),
         (int)__real__(-u), (int)__imag__(-u));

  /* _Complex short: -(-32768) wraps in short */
  _Complex short s = -32768 + 3i;
  printf("%d %d %d %d\n",
         (int)sizeof(-s), (int)sizeof(+s),
         (int)__real__(-s), (int)__imag__(-s));

  /* unary + keeps the type and the value */
  printf("%d %d\n", (int)__real__(+c), (int)__imag__(+c));

  /* ~ on complex is the conjugate (already correct; keep it working) */
  printf("%d %d\n", (int)__real__(~c), (int)__imag__(~c));

  /* unary - of a constant _Complex int folds in the front end */
  _Complex int k = 5 - 3i;
  printf("%d %d\n", (int)__real__(-k), (int)__imag__(-k));

  /* floating complex keeps working (the path that was already right) */
  _Complex double d = -1.5 + 2.5i;
  printf("%d %d\n", (int)__real__(-d), (int)__imag__(-d));

  return 0;
}