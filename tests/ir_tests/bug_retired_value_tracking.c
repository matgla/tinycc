/* Wrong code of the flat value_tracking pass (now gone; the folds are in SSA):
 * constants kept over edges and stores it did not see.  ptr_slot: ptr_local_fwd
 * took a store through a pointer for an access of the pointer's own slot. */
#include <stdio.h>
#define NI __attribute__((noinline))

NI int goto_label(int n) { int x = 0; void *p = &&L; int *q = &x; if (n) { *q = 5; goto *p; } *q = 9; L: return x + 7; }

NI int after_return(int c, int v) { int x = v; int *p = &x; __asm__ goto("" : : : : Z); if (c) { *p = 2; return x; } return x + 100; Z: return 0; }

NI int asm_edge(int k)
{
  int v, n = 0;
  int *q = &v;
  *q = 3;
#ifdef __arm__
  __asm__ goto("cmp %0, #0; bne %l[L]" : : "r"(k) : "cc" : L);
#else
  __asm__ goto("testl %0, %0; jne %l[L]" : : "r"(k) : "cc" : L);
#endif
  *q = 8;
L:
  n = v + 1;
  return n;
}

NI int alias_store(int k) { float x = (float)k, y = 3.5f; x = y * 2.0f; float *p = &x; *p = y + 1.0f; return (int)x; }
NI int alias_store_d(int k) { double x = k, y = 3.5; x = y * 2.0; double *p = &x; *p = y + 1.0; return (int)x; }

NI int *hide(int *p) { return p; }
NI int unknown_store(void) { int x = 0; int *p = hide(&x); *(volatile int *)&x = 10; *p = 20; return x; }

/* The level must not change what isinf(-inf) returns. */
extern int isinf(double);
NI int is_inf(double x) { return isinf(x); }
NI int minus_inf(void) { double d = -1e300; d = d * 1e300; return isinf(d); }

int obj = 77;
NI int ptr_slot(int *q, int c) { int *p; *(p = q) = 0; int **pp = &p; return c + **pp; }

/* Folded at compile time; the runtime must agree. */
NI int helpers(void)
{
  double a = 1.5, b = 2.5, n = __builtin_nan("");
  float f = 1.5f, g = 2.5f;
  long long l = -1000000000007LL, m = 13;
  int r = 0;
  if (a < b) r |= 1;
  if (a >= b) r |= 2;
  if (n < b) r |= 4;
  if (n != b) r |= 8;
  if (f == g) r |= 16;
  if (f <= g) r |= 32;
  if (a + b - 0.25 == 3.75) r |= 64;
  if (l % m == -8 && l / m == -76923076923LL) r |= 128;
  if ((int)(a * b) == 3) r |= 256;
  return r;
}

int main(void)
{
  printf("%d %d\n", goto_label(0), goto_label(1));
  printf("%d %d\n", after_return(0, 9), after_return(1, 9));
  printf("%d %d\n", asm_edge(0), asm_edge(1));
  printf("%d %d %d\n", alias_store(3), alias_store_d(3), unknown_store());
  printf("%d\n", minus_inf() == is_inf(-1e300 * 1e300));
  int r = ptr_slot(&obj, 5);
  printf("%d %d\n", r, obj);
  printf("%d\n", helpers());
  return 0;
}
