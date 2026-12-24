/* ssa:loop_unroll_partial: a pointer and a counter in one loop, the bound
 * written in the body (must stay a loop), volatile accesses (must stay a
 * loop), wraps of unsigned counters at 0 and the counter and pointer read
 * after the loop. */
#include <stdio.h>

int a[1100], b[1100];
volatile int vsink;
volatile int vsrc[8] = {3, 1, 4, 1, 5, 9, 2, 6};

__attribute__((noinline)) int both(int *d, const int *s, int n) { int i = 0; while (n--) { *d++ = *s++ + i; i += 3; } return i + n; }
__attribute__((noinline)) int ctr_and_ptr(int *p, int n) { int i; for (i = 0; i < n; i++) *p++ = i * i; return (int)(p - b) + i; }
__attribute__((noinline)) int end_written(const int *p, const int *e) { int s = 0; while (p != e) { if (*p & 1) e--; s += *p++; if (p > e) break; } return s; }
__attribute__((noinline)) int end_written2(const int *p, const int *e) { int s = 0; for (; p < e; p++) { s += *p; e -= (*p & 3) == 0; } return s; }
__attribute__((noinline)) int ctr_written(int n) { int s = 0; while (n--) { s += n; n -= (n & 7) == 3; } return s * 100 + n; }
__attribute__((noinline)) int vol_dst(const int *s, int n) { while (n--) vsink = *s++; return vsink; }
__attribute__((noinline)) int vol_src(unsigned n) { unsigned s = 0; const volatile int *p = vsrc; while (n--) s = s * 3 + p[n & 7]; return s; }
__attribute__((noinline)) int vol_ctr(int n) { volatile int c = n; int s = 0; while (c--) s += 2; return s; }
__attribute__((noinline)) unsigned wrap0(unsigned n) { unsigned s = 0; while (n--) s += n; return s ^ n; }
__attribute__((noinline)) unsigned wrap_ne(unsigned n) { unsigned s = 0; for (; n != 0; n--) s = s * 31 + n; return s + n; }
__attribute__((noinline)) int ptr_after(const int *p, int n) { const int *q = p; while (n-- > 0) q++; return (int)(q - p) + n; }
__attribute__((noinline)) int two_ptrs_ctr(int *d, const int *s, unsigned n) { int t = 0; for (; n; n--) { t += *s; *d = t; d++; s++; } return t; }
__attribute__((noinline)) int sum_mixed(const int *p, const int *e, int k) { int s = 0; while (p < e) { s += *p * k; p++; k--; } return s + k; }

int main(void)
{
  for (int i = 0; i < 1100; i++) { a[i] = i * 9 - 200; b[i] = 0; }
  int ns[] = {0, 1, 2, 3, 4, 5, 7, 8, 9, 15, 16, 17, 100, 1001};
  unsigned long long h = 0;
  for (unsigned k = 0; k < sizeof ns / sizeof ns[0]; k++)
  {
    int n = ns[k];
    long long r[14];
    r[0] = both(b, a, n); r[1] = n ? b[n - 1] : -7;
    r[2] = ctr_and_ptr(b + 1, n);
    r[3] = end_written(a, a + n);
    r[4] = end_written2(a + 1, a + 1 + n);
    r[5] = ctr_written(n);
    r[6] = vol_dst(a + 2, n);
    r[7] = vol_src(n);
    r[8] = vol_ctr(n);
    r[9] = wrap0(n);
    r[10] = wrap_ne(n);
    r[11] = ptr_after(a, n) + ptr_after(a, -n);
    r[12] = two_ptrs_ctr(b, a, n) + b[n];
    r[13] = sum_mixed(a, a + n, n);
    printf("n=%d", n);
    for (int x = 0; x < 14; x++) printf(" %lld", r[x]);
    printf("\n");
    for (int x = 0; x < 14; x++) h = h * 1000003u + (unsigned long long)r[x];
  }
  printf("%u %u\n", wrap0(0), wrap_ne(0));
  printf("%llu\n", h);
  return 0;
}
