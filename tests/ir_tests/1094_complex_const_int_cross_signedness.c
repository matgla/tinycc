/* docs/bugs/complex-int-const-source-takes-dest-signedness.md:
 * Assigning a constant _Complex integer built the conversion source temp with
 * the destination's signedness (vstore_value_1 read vtop->type after popping
 * the constant), so a signed source was zero-extended into an unsigned
 * destination and an unsigned source sign-extended into a signed one.  The
 * first four cases miscompile at every -O level on the unfixed tree.  The
 * last three are controls (same element type / same signedness) that must
 * stay correct. */
#include <stdio.h>

__attribute__((noinline)) static void w(_Complex unsigned long long *p)
{ *p = (_Complex int)(-1 - 2i); }
__attribute__((noinline)) static void u(_Complex int *p)
{ *p = (_Complex unsigned char)(200 + 100i); }
__attribute__((noinline)) static void s(_Complex unsigned *p)
{ *p = (_Complex signed char)(-3 - 4i); }
__attribute__((noinline)) static void f(_Complex double *p)
{ *p = (_Complex unsigned)(3000000000u + 4000000000u * 1i); }

/* controls: correct before and after the fix */
__attribute__((noinline)) static void same(_Complex int *p)
{ *p = (_Complex int)(-1 - 2i); }
__attribute__((noinline)) static void samesign(_Complex long *p)
{ *p = (_Complex int)(-1 - 2i); }
__attribute__((noinline)) static void samefloat(_Complex double *p)
{ *p = (_Complex float)(1.5f + 2.5fi); }

int main(void)
{
  _Complex unsigned long long a; _Complex int b; _Complex unsigned c; _Complex double d;
  w(&a); u(&b); s(&c); f(&d);
  printf("%llx %llx\n", (unsigned long long)__real__ a, (unsigned long long)__imag__ a);
  printf("%d %d\n", __real__ b, __imag__ b);
  printf("%x %x\n", __real__ c, __imag__ c);
  printf("%.0f %.0f\n", __real__ d, __imag__ d);
  _Complex int e; _Complex long g; _Complex double h;
  same(&e); samesign(&g); samefloat(&h);
  printf("%d %d\n", __real__ e, __imag__ e);
  printf("%ld %ld\n", (long)__real__ g, (long)__imag__ g);
  printf("%.1f %.1f\n", __real__ h, __imag__ h);
  return 0;
}