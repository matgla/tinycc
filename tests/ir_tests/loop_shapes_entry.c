/* Loops that a pass which copies a header, moves an invariant or splits an edge can get wrong and that
 * gen_loop_shapes.py does not make: odd entries, exits out of two levels, values that swap on the back edge, loads and
 * divisions only a guard makes safe. */
#include <stdio.h>
#define NI __attribute__((noinline))

NI int swap_phis(int a, int b, int n) { while (n-- > 0) { int t = a; a = b; b = t; } return a * 10 + b; }
NI int rotate3(int a, int b, int c, int n) { for (int i = 0; i < n; i++) { int t = a; a = b; b = c; c = t; } return a * 100 + b * 10 + c; }
NI int lost_copy(int n) { int x = 1, y; do { y = x; x = x + 1; } while (x < n); return y; }
NI long long swap64(long long a, long long b, int n) { for (; n; n--) { long long t = a; a = b + 1; b = t; } return a * 3 + b; }

/* the header's value is read in the body, behind the loop, and by the next trip */
NI int header_value(const int *a, int n) { int i = 0, v, s = 0; while ((v = (i < n ? a[i] : -1)) >= 0) { s = s * 3 + v; i++; } return s + v * 1000 + i; }
NI int two_tests(const char *p, const char *e) { int c = 0; while (p < e && *p != ';') { c = c * 7 + *p; p++; } return p < e ? c : ~c; }

NI int mid_entry(int x, int n) { int s = 0, i = 0; if (x) goto in; for (; i < n; i++) { s += 10; in: s += i; } return s; }
NI int two_entries(int x, int n) { unsigned s = 1; if (x & 1) goto b; a: s = s * 3 + 1; if (--n <= 0) return s; b: s = s ^ (unsigned)n; if (s & 64) { s -= 5; goto b2; } goto a; b2: if (--n > 0) goto a; return s; }
NI int duff(int n) { int s = 0, k = (n + 3) / 4; if (n <= 0) return -1; switch (n & 3) { case 0: do { s = s * 2 + 1; case 3: s += 3; case 2: s ^= 5; case 1: s += k; } while (--k > 0); } return s; }
NI int out_of_two(const int *a, int n, int want) { int i, j = -1; for (i = 0; i < n; i++) for (j = 0; j < n; j++) if (a[i] * a[j] == want) goto out; return -1; out: return i * 100 + j; }

NI int computed(const unsigned char *p)
{
  static const void *const op[] = {&&add, &&dbl, &&loop, &&stop};
  int s = 1, trips = 3; const unsigned char *pc = p;
  goto *op[*pc++];
add: s += *pc++; goto *op[*pc++];
dbl: s *= 2; goto *op[*pc++];
loop: if (--trips) pc = p; goto *op[*pc++];
stop: return s;
}

/* may not run before the guard: a null pointer, a zero divisor, a volatile read */
struct R { int mask; const int *tab; };
NI int guarded_load(const struct R *r, int n) { int s = 0; for (int i = 0; i < n; i++) s += r->tab[i & r->mask]; return s; }
NI int guarded_div(int a, int b, int n) { int s = 0; for (int i = 0; i < n; i++) if (b) s += a / b + i; return s; }
volatile int V;
NI int volatile_header(int n) { int s = 0; while (V < n) { s += V; V = V + 1; } return s; }
NI int zero_div_header(int d, int n) { int i = 0; while (n && i < 100 / n) { i += d; } return i; }

int GG;
NI void bump(void) { GG++; }
NI int global_bound(int n) { int s = 0; GG = n; for (int i = 0; i < GG; i++) { s += GG; if (i == 1) bump(); if (i > 20) break; } return s; }
NI int alias_bound(int *lim, int *q, int n) { int s = 0; *lim = n; for (int i = 0; i < *lim; i++) { q[0] = 3; s += *lim * 10 + i; } return s; }
NI int escaped_counter(int n) { int s = 0; for (int i = 0; i < n; i++) { int *p = &i; if (s % 3 == 1) *p += 1; s += i + 1; } return s; }

NI unsigned wrap_down(unsigned n) { unsigned s = 0; for (unsigned i = n; i-- > 0;) s = s * 5 + i; return s; }
NI int uchar_wrap(unsigned char from) { int c = 0; for (unsigned char i = from; i != 3; i++) c++; return c; }
NI int near_max(int from) { int c = 0; for (int i = from; i < 0x7fffffff; i++) c++; return c; }
NI int step_past(int n) { int i; for (i = 0; i < n; i += 7) ; return i; }
NI long long wide(long long from, int n) { long long s = 0; for (long long i = from; i < from + n; i++) s ^= i * 3; return s; }
NI int ptr_down(const int *a, int n) { int s = 0; for (const int *p = a + n; p != a;) s = s * 3 + *--p; return s; }
NI int two_counters(const int *a, int n) { int s = 0; for (int i = 0, j = n - 1; i < j; i++, j--) s += a[i] * (j + 1) - a[j]; return s; }

struct P { int x, y; long long z; };
NI struct P carry(struct P p, int n) { for (int i = 0; i < n; i++) { struct P q = {p.y + 1, p.x, p.z + p.x}; p = q; } return p; }
NI int vla(int n) { int s = 0; for (int i = 1; i <= n; i++) { int v[i]; for (int j = 0; j < i; j++) v[j] = j * i; s += v[i - 1] + (int)sizeof v; } return s; }
NI float flt(int n) { float f = 1.0f; for (int i = 0; i < n; i++) f = f * 0.5f + (float)i; return f; }
NI int fill(int k) { int t[4][4], s = 0; for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) t[i][j] = i * j + k; for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) s = s * 3 + t[j][i]; return s; }

int main(void)
{
  static const int a[] = {3, 1, 4, 1, 5, 9, 2, 6};
  static const unsigned char code[] = {0, 5, 1, 2, 0, 1, 3};
  static const struct R none = {0, 0}, some = {3, a};
  static const char text[] = "ab;cdef";
  int lim;
  for (int n = 0; n < 7; n++) {
    struct P p = carry((struct P){1, 2, 3}, n);
    printf("%d: %d %d %d %lld | %d %d |", n, swap_phis(1, 2, n), rotate3(1, 2, 3, n), lost_copy(n), swap64(5, 1LL << 33, n),
           header_value(a, n), two_tests(text, text + n));
    printf(" %d %d %d %d %d %d |", mid_entry(0, n), mid_entry(1, n), two_entries(n, n), two_entries(n + 1, n * 5), duff(n),
           out_of_two(a, n + 1, 5));
    printf(" %d %d %d %d |", guarded_load(n ? &some : &none, n), guarded_div(20, n % 3, n), zero_div_header(n + 1, n), (V = 2, volatile_header(n)));
    printf(" %d %d %d |", global_bound(n), alias_bound(&lim, &lim, n), escaped_counter(n));
    printf(" %u %d %d %d %lld %d %d |", wrap_down((unsigned)n), uchar_wrap((unsigned char)(n * 50)), near_max(0x7fffffff - n), step_past(n * 9),
           wide(0xfffffffeLL, n), ptr_down(a, n), two_counters(a, n));
    printf(" %d %d %lld %d %d %d\n", p.x, p.y, p.z, vla(n), (int)(flt(n) * 1000), fill(n));
  }
  printf("%d %d %d\n", computed(code), guarded_load(0, 0), two_tests(text, text));
  return 0;
}
