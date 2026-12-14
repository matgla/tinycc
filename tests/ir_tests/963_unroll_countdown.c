/* ssa:loop_unroll_partial: count-down loops, the counter a parameter tested
 * against zero -- `while (n--)`, `for (; n; n--)`, `do ... while (--n)`,
 * `while (n-- > 0)` -- over trip counts around the unroll factors.  The
 * counter's value after the loop is part of the result: `n--` leaves -1
 * (UINT_MAX unsigned) behind, the remainder has to run the last test. */
#include <stdio.h>

int a[1100];
unsigned left_u;
int left_i;

__attribute__((noinline)) int post_dec(const int *p, int n) { int s = 0; while (n--) s += *p++; left_i = n; return s; }
__attribute__((noinline)) int post_dec_u(const int *p, unsigned n) { unsigned s = 0; while (n--) s = s * 3 + *p++; left_u = n; return s; }
__attribute__((noinline)) int for_ne(const int *p, unsigned n) { int s = 0; for (; n; n--) s ^= *p++ + (int)n; left_u = n; return s; }
__attribute__((noinline)) int do_pre(const int *p, int n) { int s = 0; do { s += *p++ * 2; } while (--n); left_i = n; return s; }
__attribute__((noinline)) int do_post_u(const int *p, unsigned n) { int s = 0; do { s += *p++; } while (n--); left_u = n; return s; }
__attribute__((noinline)) int post_gt(const int *p, int n) { int s = 0; while (n-- > 0) s += *p++ - 1; left_i = n; return s; }
__attribute__((noinline)) int pre_ne(const int *p, int n) { int s = 0; while (--n) s += *p++; left_i = n; return s; }
__attribute__((noinline)) int index_down(const int *p, int n) { unsigned s = 0; while (n--) s = s * 5 + p[n]; return s; }
__attribute__((noinline)) int u_gt0(const int *p, unsigned n) { int s = 0; while (n-- > 0) s += *p++; left_u = n; return s; }
__attribute__((noinline)) int step2_gt(const int *p, int n) { int s = 0; for (; n > 0; n -= 2) s += *p++; left_i = n; return s; }
__attribute__((noinline)) long long ll_dec(const int *p, long long n) { long long s = 0; while (n--) s += *p++; return s * 10 + (n == -1); }
__attribute__((noinline)) int short_dec(const int *p, short n) { int s = 0; while (n--) s += *p++; return s; }
__attribute__((noinline)) int count_only(unsigned n) { int s = 0; for (; n; n--) s += (int)(n & 7); return s; }
__attribute__((noinline)) int big_ctr(unsigned n) { int s = 0; unsigned m = n; while (m--) s += 3; return s; }

int main(void)
{
  for (int i = 0; i < 1100; i++) a[i] = i * 13 - 400;
  int ns[] = {0, 1, 2, 3, 4, 5, 7, 8, 9, 15, 16, 17, 100, 1001};
  unsigned long long h = 0;
  for (unsigned k = 0; k < sizeof ns / sizeof ns[0]; k++)
  {
    int n = ns[k];
    int r[22];
    r[0] = post_dec(a, n); r[1] = left_i;
    r[2] = post_dec_u(a + 1, n); r[3] = (int)left_u;
    r[4] = for_ne(a + 2, n); r[5] = (int)left_u;
    r[6] = n ? do_pre(a, n) : 0; r[7] = n ? left_i : 0;
    r[8] = do_post_u(a + 3, n); r[9] = (int)left_u;
    r[10] = post_gt(a, n); r[11] = left_i;
    r[12] = post_gt(a, -n); r[13] = left_i;
    r[14] = n ? pre_ne(a + 1, n) : 0; r[15] = n ? left_i : 0;
    r[16] = index_down(a, n);
    r[17] = u_gt0(a + 4, n); r[18] = (int)left_u;
    r[19] = step2_gt(a, n); r[20] = left_i;
    r[21] = short_dec(a, (short)n) + count_only(n);
    printf("n=%d", n);
    for (int x = 0; x < 22; x++) printf(" %d", r[x]);
    printf(" %lld\n", ll_dec(a, n));
    for (int x = 0; x < 22; x++) h = h * 1000003u + (unsigned)r[x];
  }
  printf("%d %d\n", big_ctr(0), big_ctr(100003));
  printf("%llu\n", h);
  return 0;
}
