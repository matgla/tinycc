/* A pointer one past an array's end can be indexed back into the array.  dse
 * took `t + 4` for the address of whatever object comes next in the frame and
 * dropped the stores through it; likewise those below an address inside it.  The other functions check the same address
 * in the passes that forward a frame slot's value, and what ssa:slot_const may
 * and may not conclude about a slot. */
#include <stdio.h>
#include <string.h>
#define NI __attribute__((noinline))

NI int back_index(int k) { int t[4]; t[0] = 1; t[1] = 2; t[2] = 3; t[3] = 4; int *e = t + 4; for (int i = -1; i >= -k; i--) e[i] = 9; return t[3] * 10 + t[2]; }
NI int back_walk(int k) { int t[4] = {1, 2, 3, 4}; int *e = t + 4; while (k--) *--e = 7; return t[0] * 1000 + t[1] * 100 + t[2] * 10 + t[3]; }
NI int mid_index(int k) { int t[4]; t[0] = 1; t[1] = 2; t[2] = 3; t[3] = 4; int *e = t + 2; for (int i = 1; i <= k; i++) e[-i] = 8; return t[0] * 10 + t[1]; }
NI void set_last(int *e) { e[-1] = 77; }
NI int back_call(int k) { int t[4], u[2]; t[2] = 3; t[3] = 4; u[0] = 5; u[1] = 6; if (k) set_last(t + 4); if (k > 1) set_last(u + 2); return t[3] * 100 + u[1]; }

/* Not escaping: one constant store before the calls and the loop. */
struct range { const char *p; unsigned n; };
NI void sink(int *p, int v) { *p += v; }
NI int over_calls(int *out, int k)
{
  struct range r; const struct range *q = &r;
  r.p = "abc"; r.n = 3;
  for (int i = 0; i < k; i++) { sink(out, i); *out += q->n; }
  return *out + r.n;
}

/* Two stores, the second not on every path, or inside the loop after the read. */
NI int maybe_second(int c, int *out) { int a[2]; a[0] = 1; a[1] = 2; if (c) a[0] = 5; sink(out, 1); return a[0] * 10 + a[1]; }
NI int loop_second(int k, int *out) { int a[2], s = 0; a[0] = 1; a[1] = 2; for (int i = 0; i < k; i++) { s += a[0]; sink(out, 1); a[0] = 100; } return s + a[1]; }
/* The second store dominates the read. */
NI int last_wins(int k, int *out) { int a[2] = {0, 0}; a[0] = 4; for (int i = 0; i < k; i++) sink(out, 1); return a[0] * 10 + a[1]; }

/* An address held by a variable whose own address is taken, or by memory. */
NI int through(int **pp) { **pp = 55; return 1; }
NI int held_by_var(int k) { int x[2], *p; x[0] = 1; x[1] = 2; p = x; if (k) through(&p); return x[0]; }
struct box { int *p; int v; };
NI int held_by_memory(int k) { int x[2]; struct box b[2]; x[0] = 1; x[1] = 2; b[0].p = x; b[1].p = x + 1; if (k) *b[k & 1].p = 8; return x[0] * 10 + x[1]; }
NI int picked(int c) { int a[2], b[2]; a[0] = 1; a[1] = 2; b[0] = 3; b[1] = 4; int *p = c ? a : b; *p = 9; return a[0] * 1000 + a[1] * 100 + b[0] * 10 + b[1]; }

/* Reads of another width or sign than the store, and over two stores. */
union u { unsigned w; signed char c[4]; unsigned char b[4]; short h[2]; unsigned long long d; };
NI int narrow(int *out) { union u x; x.w = 0x80ff7f01u; sink(out, 1); return x.c[0] + x.c[1] * 2 + x.c[2] * 3 + x.b[2] * 5 + x.h[1]; }
NI unsigned two_stores(int *out) { union u x; x.w = 0x11223344u; x.b[1] = 0xaa; sink(out, 1); return x.w; }
NI int wide(int *out) { union u x; x.d = 0x123456789abcdef0ull; sink(out, 1); return x.w == 0x9abcdef0u && x.d >> 32 == 0x12345678u && x.b[7] == 0x12; }
NI int with_memset(int k, int *out) { int a[4]; a[1] = 3; if (k) memset(a, 0, sizeof a); sink(out, 1); return a[1]; }

int main(void)
{
  int o = 0;
  printf("%d %d %d %d\n", back_index(0), back_index(1), back_index(2), back_walk(3));
  printf("%d %d %d\n", mid_index(0), mid_index(1), mid_index(2));
  printf("%d %d %d\n", back_call(0), back_call(1), back_call(2));
  printf("%d\n", over_calls(&o, 3));
  printf("%d %d %d %d\n", maybe_second(0, &o), maybe_second(1, &o), loop_second(3, &o), last_wins(2, &o));
  printf("%d %d %d %d %d %d\n", held_by_var(0), held_by_var(1), held_by_memory(0), held_by_memory(1), held_by_memory(2), picked(1));
  printf("%d %d %x %d\n", picked(0), narrow(&o), two_stores(&o), wide(&o));
  printf("%d %d\n", with_memset(0, &o), with_memset(1, &o));
  return 0;
}
