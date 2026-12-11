/* x86_64 ssa:sum_idiom: reduction loops over char/short/int elements become
 * SSE2 helper calls (lib/x86_64_vsum.S); the g* loops must stay loops.  Any
 * target: the sums are checked against the plain loops' results. */
#include <stdio.h>
signed char sc[300]; unsigned char uc[300]; short ss[300]; unsigned short us[300]; int si[300]; unsigned ui[300];
signed char ch[300];
__attribute__((noinline)) int f1(int n) { int s = 0; for (int i = 0; i < n; i++) s += sc[i]; return s; }
__attribute__((noinline)) int f2(int n) { int s = 7; for (int i = 3; i < n; i++) s += uc[i]; return s; }
__attribute__((noinline)) int f3(int lo, int n) { int s = 0; for (int i = lo; i < n; i++) s += ss[i]; return s; }
__attribute__((noinline)) int f4(int n) { int s = 0; for (int i = 0; i < n; i++) s += us[i]; return s; }
__attribute__((noinline)) int f5(int *p, int n) { int s = -1; for (int i = 0; i < n; i++) s += p[i]; return s; }
__attribute__((noinline)) unsigned f6(int n) { unsigned s = 0; for (int i = 0; i < n; i++) s += ui[i]; return s; }
__attribute__((noinline)) int f7(int n) { int s = 0, i; for (i = 0; i < n; i++) s += (unsigned char)ch[i]; return s * 1000 + i; }
__attribute__((noinline)) int f8(int n) { int s = 0; for (int i = 0; i < n; i++) s += ch[i]; return s; }
/* must stay loops */
__attribute__((noinline)) int g1(int n) { int s = 0; for (int i = 0; i < n; i += 2) s += si[i]; return s; }
__attribute__((noinline)) int g2(int n) { int s = 0; for (int i = 0; i < n; i++) { s += si[i]; si[i] = s & 3; } return s; }
__attribute__((noinline)) int g3(int n) { int s = 0, m = 0; for (int i = 0; i < n; i++) { s += si[i]; m ^= s; } return s + m; }
__attribute__((noinline)) int g4(int n) { int s = 0; for (int i = 0; i <= n; i++) s += si[i]; return s; }
__attribute__((noinline)) long long g5(int n) { long long s = 0; for (int i = 0; i < n; i++) s += si[i]; return s; }
__attribute__((noinline)) int g6(int n) { int s = 0; for (int i = 0; i < n; i++) s += si[n - i]; return s; }
int main(void) {
  for (int i = 0; i < 300; i++) { sc[i] = i * 13 - 100; uc[i] = i * 7 + 200; ss[i] = i * 977 - 30000; us[i] = i * 1999 + 1000;
    si[i] = i * 100003 - 7; ui[i] = 0xF0000000u + i * 12345; ch[i] = i * 5 + 128; }
  int ns[] = {-3, 0, 1, 2, 3, 15, 16, 17, 31, 32, 33, 100, 299};
  for (unsigned k = 0; k < sizeof ns / sizeof ns[0]; k++) { int n = ns[k];
    int a1 = f1(n), a2 = f2(n), a3 = f3(n > 5 ? 5 : 0, n), a4 = f4(n), a5 = f5(si + 1, n); unsigned a6 = f6(n); int a7 = f7(n), a8 = f8(n);
    int b1 = g1(n), b3 = g3(n), b4 = g4(n < 299 ? n : 298); long long b5 = g5(n); int b6 = g6(n > 0 && n < 299 ? n : 1), b2 = g2(n < 290 ? n : 290);
    printf("%d %d %d %d %d %d %u %d %d | %d %d %d %d %lld %d\n", n, a1, a2, a3, a4, a5, a6, a7, a8, b1, b2, b3, b4, b5, b6); }
  return 0;
}
