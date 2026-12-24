/* ssa:loop_unroll_partial: the IV's copy and stepped value read in the body
 * (the copies keep them, at their offsets), `*++p` next to `*p++`, a loop
 * entered by a goto as well as by falling in, void loops ending the function,
 * steps of 2 and 4 on count-down counters, and a counter that is also stored. */
#include <stdio.h>

int a[1100], b[1100];
int g_last;

__attribute__((noinline)) int pre_read(unsigned n) { int s = 0; for (; n; n--) s += (int)n * 3; return s; }
__attribute__((noinline)) int post_read(int n) { unsigned s = 0; while (n--) s = s * 2 + n; return s; }
__attribute__((noinline)) int both_reads(const int *p, int n) { int s = 0; while (n-- > 0) { s += *p++ * n; s ^= p[0]; } return s; }
__attribute__((noinline)) int preinc(const int *p, const int *e) { int s = 0; while (p != e) s += *++p; return s; }
__attribute__((noinline)) int mixinc(const int *p, int n) { int s = 0; for (; n; n--) { s += *p++; s -= *++p; } return s; }
__attribute__((noinline)) int via_goto(const int *p, int n, int skip) { int s = 0; if (skip) goto in; s = 100; while (n--) { s += *p++; in:; } return s; }
__attribute__((noinline)) void zero_words(int *p, int *e) { while (p < e) *p++ = 0; }
__attribute__((noinline)) void rev_copy(int *d, const int *s, unsigned n) { d += n; while (n--) *--d = *s++; }
__attribute__((noinline)) int down2(int n) { int s = 0; while (n > 0) { s += n; n -= 2; } return s * 10 + n; }
__attribute__((noinline)) int down4_ne(unsigned n) { int s = 0; for (n *= 4; n != 0; n -= 4) s += (int)(n & 31); return s; }
__attribute__((noinline)) int ctr_stored(int n) { int s = 0; while (n--) { g_last = n; s += a[n & 1023]; } return s; }
__attribute__((noinline)) unsigned long long ll_walk(const long long *p, const long long *e) { unsigned long long s = 0; while (p < e) s = s * 3 + (unsigned long long)*p++; return s; }

int main(void)
{
  long long ll[300];
  for (int i = 0; i < 1100; i++) { a[i] = i * 11 - 500; b[i] = 1; }
  for (int i = 0; i < 300; i++) ll[i] = (long long)i * 1000003 - 7;
  int ns[] = {0, 1, 2, 3, 4, 5, 7, 8, 9, 15, 16, 17, 100, 501};
  unsigned long long h = 0;
  for (unsigned k = 0; k < sizeof ns / sizeof ns[0]; k++)
  {
    int n = ns[k], m = n < 290 ? n : 290;
    long long r[16];
    r[0] = pre_read(n); r[1] = post_read(n < 30 ? n : 30); r[2] = both_reads(a, n);
    r[3] = preinc(a, a + n); r[4] = mixinc(a, n);
    r[5] = via_goto(a, n, 0); r[6] = n ? via_goto(a, n - 1, 1) : 0;
    for (int i = 0; i < 1100; i++) b[i] = 1;
    zero_words(b + 1, b + 1 + n); r[7] = b[0] + b[n] + b[n + 1];
    rev_copy(b, a, n); r[8] = n ? b[0] - b[n - 1] : 0;
    r[9] = down2(n); r[10] = down2(-n); r[11] = down4_ne(n);
    g_last = -9; r[12] = ctr_stored(n); r[13] = g_last;
    r[14] = (long long)ll_walk(ll, ll + m);
    r[15] = (long long)ll_walk(ll + m, ll);
    printf("n=%d", n);
    for (int x = 0; x < 16; x++) printf(" %lld", r[x]);
    printf("\n");
    for (int x = 0; x < 16; x++) h = h * 1000003u + (unsigned long long)r[x];
  }
  printf("%llu\n", h);
  return 0;
}
