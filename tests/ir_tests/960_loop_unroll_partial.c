/* ssa:loop_unroll_partial: counted loops with a runtime trip count, unrolled
 * with the original loop as the remainder.  Each loop runs over trip counts
 * around the unroll factors; the shapes that must stay loops (a bound written
 * in the body, an early break) are checked the same way. */
#include <stdio.h>

int a[2100], b[2100];
volatile int vsink;

__attribute__((noinline)) int up_lt(int lo, int n) { int s = 0; for (int i = lo; i < n; i++) s += i * 3 + 1; return s; }
__attribute__((noinline)) int up_le(int lo, int n) { int s = 0; for (int i = lo; i <= n; i++) s ^= i * 7; return s; }
__attribute__((noinline)) int up_ne(int lo, int n) { int s = 0; for (int i = lo; i != n; i++) s += i & 5; return s; }
__attribute__((noinline)) int down_ge(int n) { int s = 0; for (int i = n - 1; i >= 0; i--) s = (s * 3 + i) & 0xfffff; return s; }
__attribute__((noinline)) int down_gt(int hi, int lo) { int s = 0; for (int i = hi; i > lo; i -= 2) s += i; return s; }
__attribute__((noinline)) int step8(int n) { int s = 0; for (int i = 0; i < n; i += 8) s += i; return s; }
__attribute__((noinline)) int step1024(int lo, int n) { int s = 0; for (int i = lo; i < n; i += 1024) s += i >> 3; return s; }
__attribute__((noinline)) int step3(int n) { int s = 0; for (int i = 0; i < n; i += 3) s += i; return s; }
__attribute__((noinline)) unsigned uwrap_ne(unsigned lo, unsigned hi) { unsigned s = 0; for (unsigned i = lo; i != hi; i++) s = s * 31 + i; return s; }
__attribute__((noinline)) unsigned uwrap_lt(unsigned lo, unsigned hi) { unsigned s = 0; for (unsigned i = lo; i < hi; i++) s += i; return s; }
__attribute__((noinline)) unsigned udown(unsigned n) { unsigned s = 0; for (unsigned i = n; i > 0; i--) s += i * i; return s; }
__attribute__((noinline)) int smax_le(int lo) { int s = 0; for (int i = lo; i <= 0x7ffffff0; i += 4) s += i & 0xff; return s; }
__attribute__((noinline)) int bound_written(int n) { int s = 0; for (int i = 0; i < n; i++) { s += i; if (s & 1) n--; } return s * 1000 + n; }
__attribute__((noinline)) int bound_written2(int n) { int s = 0; for (int i = 0; i < n; i++) { s += i; n -= i & 1; } return s * 1000 + n; }
__attribute__((noinline)) int early_break(int n, int stop) { int i, s = 0; for (i = 0; i < n; i++) { if (a[i] == stop) break; s += a[i]; } return s * 10 + i; }
__attribute__((noinline)) void vol_store(int n) { for (int i = 0; i < n; i++) vsink = i + 1; }
__attribute__((noinline)) int vol_counter(int n) { volatile int c = 0; for (int i = 0; i < n; i++) c += 2; return c; }
__attribute__((noinline)) int carried(int n) { int x = 1, y = 0; for (int i = 0; i < n; i++) { int t = x + y + i; y = x; x = t & 0xffff; } return x * 7 + y; }
__attribute__((noinline)) int fill_sum(int n, int k) { for (int i = 0; i < n; i++) a[i] = k * i + 1; int s = 0; for (int i = 0; i < n; i++) s += a[i] ^ b[i]; return s; }
__attribute__((noinline)) int copy_add(int *d, const int *s, int n) { for (int i = 0; i < n; i++) d[i] = s[i] + i; return n > 0 ? d[n - 1] : -1; }
__attribute__((noinline)) int ptr_walk(int *p, int *e) { int s = 0; while (p < e) s += *p++; return s; }
__attribute__((noinline)) int read_after_step(int n) { int s = 0; for (int i = 0; i < n;) { s += a[i]; i++; s ^= i; } return s; }
__attribute__((noinline)) int postinc_store(int n, int v) { int i = 0; while (i < n) b[i++] = v + i; int s = 0; for (int j = 0; j < n; j++) s += b[j]; return s + i; }
__attribute__((noinline)) int iv_after(int lo, int n) { int i; for (i = lo; i < n; i++) a[i] = i; return i; }
__attribute__((noinline)) int do_while(int lo, int n) { int i = lo, s = 0; do { s += i; } while (++i < n); return s * 100 + i; }
__attribute__((noinline)) long long ll_loop(long long lo, long long n) { long long s = 0; for (long long i = lo; i < n; i++) s += i * 3; return s; }
__attribute__((noinline)) int two_ivs(int n) { int s = 0, j = 100; for (int i = 0; i < n; i++) { s += i * j; j -= 3; } return s + j; }
__attribute__((noinline)) int const_256(void) { int s = 0; for (int i = 0; i < 256; i++) s += a[i] * 3; return s; }
__attribute__((noinline)) int const_1001(void) { int s = 0; for (int i = 0; i < 1001; i++) s ^= b[i] + i; return s; }
__attribute__((noinline)) int const_down(void) { int s = 0; for (int i = 40; i >= 3; i -= 2) s = (s * 5 + a[i]) & 0xfffff; return s; }
__attribute__((noinline)) unsigned const_ne(void) { unsigned s = 0; for (unsigned i = 0xfffffff0u; i != 0x10; i++) s = s * 3 + i; return s; }
__attribute__((noinline)) int const_le(void) { int s = 0; for (int i = 3; i <= 66; i++) a[i + 1000] = s += i; return s; }
__attribute__((noinline)) int const_20_store(void) { for (int i = 0; i < 20; i++) b[i + 1500] = i * i; return b[1519] + b[1500]; }
__attribute__((noinline)) int addr_biv(int n) { int a = 1, s = 0; int *p = &a; for (int i = 0; i < n; i++) { s += *p; a++; } return s * 100 + a; }
__attribute__((noinline)) int short_body_float(int n) { float f = 0; for (int i = 0; i < n; i++) f += (float)i * 0.5f; return (int)f; }

int main(void)
{
  for (int i = 0; i < 2100; i++) { a[i] = i * 17 - 300; b[i] = i * 5 + 3; }
  int ns[] = {-2, 0, 1, 2, 3, 4, 5, 7, 8, 9, 15, 16, 17, 100, 1001};
  unsigned long long h = 0;
  for (unsigned k = 0; k < sizeof ns / sizeof ns[0]; k++)
  {
    int n = ns[k];
    int r[24];
    r[0] = up_lt(0, n); r[1] = up_lt(-5, n); r[2] = up_le(1, n); r[3] = n >= 3 ? up_ne(3, n) : 0;
    r[4] = down_ge(n); r[5] = down_gt(n, -3); r[6] = step8(n); r[7] = step1024(-3000, n * 40);
    r[8] = step3(n); r[9] = bound_written(n); r[10] = bound_written2(n); r[11] = early_break(n > 0 ? n : 0, 7 * 17 - 300);
    vol_store(n); r[12] = vsink; r[13] = vol_counter(n); r[14] = carried(n); r[15] = fill_sum(n > 0 ? n : 0, 3);
    r[16] = copy_add(b + 1000, a + 3, n); r[17] = n > 0 ? ptr_walk(a, a + n) : 0; r[18] = read_after_step(n);
    r[19] = postinc_store(n, 9); r[20] = iv_after(n > 4 ? 4 : 0, n); r[21] = do_while(n > 0 ? 0 : 5, n);
    r[22] = two_ivs(n); r[23] = short_body_float(n);
    printf("n=%d", n);
    for (int x = 0; x < 24; x++) printf(" %d", r[x]);
    printf(" %lld\n", ll_loop(n - 10, n));
    for (int x = 0; x < 24; x++) h = h * 1000003u + (unsigned)r[x];
  }
  printf("%u %u %u\n", uwrap_ne(0xfffffffcu, 3), uwrap_ne(5, 5), uwrap_ne(0xfffffff0u, 0xffffffffu));
  printf("%u %u %u\n", uwrap_lt(0xfffffff0u, 0xffffffffu), uwrap_lt(0xffffff00u, 3), uwrap_lt(10, 23));
  printf("%u %u %u\n", udown(0), udown(5), udown(1000));
  printf("%d %d\n", smax_le(0x7fffff00), smax_le(0x7ffffff3));
  printf("%d %d %d %u %d %d\n", const_256(), const_1001(), const_down(), const_ne(), const_le(), const_20_store());
  printf("%d %d %d\n", addr_biv(0), addr_biv(4), addr_biv(9));
  printf("%llu\n", h);
  return 0;
}
