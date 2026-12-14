/* ssa:loop_const_sim must write a VAR that holds a stack address back as
 * Addr[StackLoc[off]], not as a bare immediate (docs/bugs/
 * lcs-residual-drops-stack-address.md). */
#include <stdio.h>

__attribute__((noinline)) void fill(int *a){ for(int k=0;k<60;k++) a[k]=k*3+1; }

/* Upward walk: pointer survives the loop, read and compared after it. */
__attribute__((noinline)) int f8(int k) {
  int a[60]; fill(a);
  int *p = a; int i = 0;
  for (;;) { if (i == 5) break; i += 1; p += 1; }
  return (int)(p - a) + *p + k;   /* 5 + 16 + 5 = 26 */
}

/* Downward walk: same shape with p -= 1. */
__attribute__((noinline)) int f_down(int k) {
  int a[60]; fill(a);
  int *p = &a[59]; int i = 0;
  for (;;) { if (i == 5) break; i += 1; p -= 1; }
  return *p + k;                  /* a[54] = 163; +10 = 173 */
}

/* Pointer written back but only used as an address of a further store. */
__attribute__((noinline)) int f_store(int k) {
  int a[60]; fill(a);
  int *p = a; int i = 0;
  for (;;) { if (i == 4) break; i += 1; p += 1; }
  *p = k;
  return a[4] + (int)(p - a);    /* 13 + 4 = 17 */
}

/* Control: integer-only residual must keep folding (no is_addr slot). */
__attribute__((noinline)) int f_int(int k) {
  int a[60]; fill(a);
  int s = 0; int i = 0;
  for (;;) { if (i == 5) break; s += a[i]; i += 1; }
  return s + k;                  /* 35 + 1 = 36 */
}

int main(void) {
  printf("%d %d %d %d\n", f8(5), f_down(10), f_store(7), f_int(1));
  return 0;
}