/* Same-array accesses d elements apart in vectorized loops (x86_64): a read
 * ahead before the write, or d >= the lanes either way, needs no run-time
 * check; a[i] = a[i - 1] .. a[i - 3], or a write before a near read-ahead,
 * keep it (and run scalar when the ranges meet). */
#include <stdio.h>
__attribute__((noinline)) void sdown(int *a, int n) { for (int i = 0; i < n - 1; i++) a[i] = a[i + 1]; }
__attribute__((noinline)) void sdown4(int *a, int n) { for (int i = 0; i < n - 5; i++) a[i] = a[i + 5] * 2; }
__attribute__((noinline)) void lag4(int *a, int n) { for (int i = 4; i < n; i++) a[i] = a[i - 4] + 1; }
__attribute__((noinline)) void lag8(int *a, int n) { for (int i = 8; i < n; i++) a[i] = a[i - 8] + 3; }
__attribute__((noinline)) void lag1(int *a, int n) { for (int i = 1; i < n; i++) a[i] = a[i - 1] + 1; }
__attribute__((noinline)) void lag3(int *a, int n) { for (int i = 3; i < n; i++) a[i] = a[i - 3] * 2; }
__attribute__((noinline)) void storefirst(int *a, int n) { for (int i = 0; i < n - 2; i++) { a[i] = i; a[i] += a[i + 2]; } }
__attribute__((noinline)) void storefirst2(int *a, int *b, int n) { for (int i = 0; i < n - 2; i++) { a[i] = b[i]; b[i] = a[i + 2]; } }
static unsigned h(const int *a, int n) { unsigned x = 0; for (int i = 0; i < n; i++) x = x * 31 + a[i]; return x; }
int main(void) {
  int a[50];
  #define R for (int i = 0; i < 50; i++) a[i] = i * 7 - 9
  R; sdown(a, 50); printf("%u\n", h(a, 50));
  R; sdown4(a, 50); printf("%u\n", h(a, 50));
  R; lag4(a, 50); printf("%u\n", h(a, 50));
  R; lag8(a, 50); printf("%u\n", h(a, 50));
  R; lag1(a, 50); printf("%u\n", h(a, 50));
  R; lag3(a, 50); printf("%u\n", h(a, 50));
  R; storefirst(a, 50); printf("%u\n", h(a, 50));
  R; int b[50]; for (int i = 0; i < 50; i++) b[i] = i; storefirst2(a, b, 50); printf("%u %u\n", h(a, 50), h(b, 50));
  R; storefirst2(a, a + 1, 40); printf("%u\n", h(a, 50));
  return 0; }
