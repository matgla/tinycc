/* ssa:slot_const: a slot whose address is out of sight keeps what was stored to
 * it up to the next call or store through an unknown pointer; a store at a
 * run-time index may have hit any element of its array. */
#include <stdio.h>
#include <stdint.h>
#define NI __attribute__((noinline))

int *keep, **keep2;
NI void see(int *p) { keep = p; }
NI void bump(void) { *keep += 100; }

NI int call_between(int x) { int a[2]; see(a); a[0] = x; a[1] = 2; int r = a[0]; bump(); return r * 1000 + a[0]; }
NI int store_between(int x, int *p) { int a[2]; see(a); a[0] = x; int r = a[0]; *keep = 7; return r * 100 + a[0] + (p != 0); }
NI int alias_arg(int x, int **pp) { int a = 1; *pp = &a; a = x; **pp = 9; return a; }
NI int pointer_changed(int x)
{
  int a[2], b[2], *p = a;
  see(b);
  keep2 = &p;
  a[0] = 1; b[0] = x;
  *keep2 = keep;
  *p = 50;
  return a[0] * 1000 + b[0];
}
NI int run_time_index(int x, int i) { int a[4]; a[0] = x; a[1] = 5; a[2] = 6; a[i] = 8; return a[0] * 1000 + a[1] * 100 + a[2]; }
NI int index_before(int x, int i) { int a[4] = {1, 2, 3, 4}; a[i] = 8; a[1] = x; return a[1] * 1000 + a[2]; }
NI int two_arrays(int c, int i, int x)
{
  int a[3], b[3];
  a[0] = x; a[1] = 2; a[2] = 3; b[0] = 4; b[1] = 5; b[2] = 6;
  int *p = c ? a : b;
  p[i] = 77;
  return a[0] * 100000 + a[1] * 1000 + b[0] * 10 + b[1];
}
NI int in_loop(int n)
{
  int a[4] = {0, 0, 0, 0}, s = 0;
  for (int i = 0; i < n; i++) { a[0] = i; a[i & 3] = i * 2; s += a[0] * 3 + a[1]; }
  return s;
}

/* the bits of a double, and back; a call in between */
union pun { double d; uint64_t u; int64_t i; uint32_t w[2]; };
NI double neg(double x) { union pun p; p.d = x; p.u ^= 1ull << 63; return p.d; }
NI uint64_t bits(double x) { union pun p; p.d = x; return p.u + 1; }
NI double from(uint64_t x) { union pun p; p.u = x; return p.d; }
NI double from_sum(uint64_t x, double y) { union pun p; p.u = x + 1; return p.d * y; }
NI int64_t sum_call(double x, int *q) { union pun p; p.d = x; see(q); return p.i - 1 + p.w[1]; }
NI float fneg(float x) { union { float f; uint32_t u; } p; p.f = x; p.u ^= 1u << 31; return p.f; }

/* constants folded through slots */
NI int fconst(void) { double a[2]; a[0] = 1.5; a[1] = 2.25; see((int *)&keep); return (int)((a[0] + a[1]) * 4) + (a[0] < a[1]); }

/* constants read as another type, and over a branch */
union fpun { float f; unsigned u; };
NI int const_puns(int c)
{
  union pun a, b; union fpun e, g;
  a.u = 0x3ff8000000000000ull; b.d = 2.0; e.u = 0x3fc00000u; g.f = -0.5f;
  if (c) see(&c);
  return (int)(a.d * 4) + (int)(b.u >> 60) * 10 + (int)(e.f * 4) * 100 + (int)(g.u >> 28) * 1000;
}
/* a store further down: it cannot come back to the read, or it can */
NI int later_store(int c, int x) { int a[2]; a[0] = 3; a[1] = 4; if (c) bump(); int r = a[0] * 10 + a[1]; if (c) a[x] = 9; return r * 100 + a[0] * 10 + a[1]; }
NI int comes_back(int n, int x)
{
  int a[2], r = 0;
  a[0] = 3; a[1] = 4;
again:
  if (n & 1) bump();
  r = r * 10 + a[0];
  a[x] = 9;
  if (--n > 0) goto again;
  return r;
}

int main(void)
{
  int q = 3, *pq = &q;
  printf("%d %d %d %d\n", call_between(4), store_between(5, &q), alias_arg(6, &pq), pointer_changed(7));
  for (int i = 0; i < 3; i++)
    printf("%d %d %d %d\n", run_time_index(3, i), index_before(9, i), two_arrays(0, i, 1), two_arrays(1, i, 1));
  printf("%d %d\n", in_loop(4), in_loop(9));
  printf("%g %llx %g %g\n", neg(2.5), (unsigned long long)bits(1.0), from(0x4004000000000000ull), from_sum(0x3fffffffffffffffull, 3.0));
  printf("%lld %g %d\n", (long long)sum_call(1.0, &q), fneg(-1.25f), fconst());
  printf("%d %d\n", const_puns(0), const_puns(1));
  keep = &q;
  printf("%d %d %d\n", later_store(0, 0), later_store(1, 0), later_store(1, 1));
  printf("%d %d %d\n", comes_back(1, 0), comes_back(3, 0), comes_back(3, 1));
  return 0;
}
