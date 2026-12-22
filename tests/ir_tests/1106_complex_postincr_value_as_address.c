#include <stdio.h>
#include <complex.h>

#define NI __attribute__((noinline))

typedef float _Complex cf;
typedef double _Complex cd;

/* Main report reproducer: post-increment of a floating _Complex. */
NI cf inc_f(cf a) { a++; return a; }
NI cf dec_f(cf a) { a--; return a; }
NI cd inc_d(cd a) { a++; return a; }

/* The report's second way: post-inc/dec of an integer _Complex
 * (int, short via value, char via pointer). */
NI int inc_i(_Complex int a) { a++; return __real__ a * 100 + __imag__ a; }
NI int dec_s(_Complex short a) { a--; return __real__ a * 100 + __imag__ a; }
NI int inc_c(_Complex char *p) { (*p)++; return __real__ *p * 100 + __imag__ *p; }
NI int dec_c(_Complex char *p) { (*p)--; return __real__ *p * 100 + __imag__ *p; }

/* Neighbouring cases the fix must keep correct. */
NI cf pre_f(cf a) { ++a; return a; }
NI cd pre_d(cd a) { --a; return a; }
NI int pre_i(_Complex int a) { ++a; return __real__ a * 100 + __imag__ a; }
NI int post_plain_int(int a) { a++; return a; }
NI cf add_c(cf a, cf b) { return a + b; }

int main(void)
{
  cf r = inc_f(1.0f + 2.0f * I);
  printf("inc_f %g %g\n", (double)__real__ r, (double)__imag__ r); /* 2 2 */
  r = dec_f(3.0f + 4.0f * I);
  printf("dec_f %g %g\n", (double)__real__ r, (double)__imag__ r); /* 2 4 */
  cd d = inc_d(1.0 + 2.0 * I);
  printf("inc_d %g %g\n", (double)__real__ d, (double)__imag__ d); /* 2 2 */

  _Complex int ci;
  __real__ ci = 3; __imag__ ci = 4;
  printf("inc_i %d\n", inc_i(ci)); /* 404 */

  _Complex short cs;
  __real__ cs = 25; __imag__ cs = 34;
  printf("dec_s %d\n", dec_s(cs)); /* 2434 */

  _Complex char cc;
  __real__ cc = 7; __imag__ cc = 8;
  printf("inc_c %d\n", inc_c(&cc)); /* 808 */
  printf("dec_c %d\n", dec_c(&cc)); /* 708 */

  cf p = pre_f(1.0f + 2.0f * I);
  printf("pre_f %g %g\n", (double)__real__ p, (double)__imag__ p); /* 2 2 */
  cd q = pre_d(5.0 - 3.0 * I);
  printf("pre_d %g %g\n", (double)__real__ q, (double)__imag__ q); /* 4 -3 */
  _Complex int pi;
  __real__ pi = 10; __imag__ pi = 20;
  printf("pre_i %d\n", pre_i(pi)); /* 1120 */
  printf("post_plain_int %d\n", post_plain_int(41)); /* 42 */

  cf s = add_c(1.0f + 2.0f * I, 3.0f + 4.0f * I);
  printf("add_c %g %g\n", (double)__real__ s, (double)__imag__ s); /* 4 6 */
  return 0;
}