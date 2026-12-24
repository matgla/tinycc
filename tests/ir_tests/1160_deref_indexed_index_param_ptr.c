/* ssa:deref_indexed: `off = i << 2` is folded into `base LOAD_INDEXED i, #2`,
 * re-reading i at the ADD. A store through a pointer to i between the SHL
 * and the ADD changes i, so the load must keep the old offset. The cases
 * after the first keep folding (or stay correct): an index whose address
 * is not taken, an address-taken index with no writer between SHL and ADD,
 * and an unrelated store between SHL and ADD. */
#include <stdio.h>

#define N __attribute__((noinline))

int a[16] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};

N int *keep(int *p) { static int *volatile s; s = p; return s; }
N void set_thru(int *p, int v) { *p = v; }

/* Store through a pointer to the parameter between SHL and ADD. */
N int f(char *b, int i, int v) {
  int *p = keep(&i);
  int off = i << 2;
  *p = v;
  int *q = (int *)(b + off);
  return v ^ *q;
}

/* Same, but the writer is a call through a pointer to the parameter. */
N int f_call(char *b, int i, int v) {
  int *p = keep(&i);
  int off = i << 2;
  set_thru(p, v);
  int *q = (int *)(b + off);
  return v ^ *q;
}

/* Store through a pointer to a local index between SHL and ADD. */
N int f_local(char *b, int i, int v) {
  int x = i;
  int *p = keep(&x);
  int off = x << 2;
  *p = v;
  int *q = (int *)(b + off);
  return v ^ *q;
}

/* Local index, address not taken: folding is safe. */
N int g_local(char *b, int i, int v) {
  int x = i;
  int off = x << 2;
  int *q = (int *)(b + off);
  return v ^ *q;
}

/* Address-taken parameter, no writer between SHL and ADD. */
N int g_param(char *b, int i, int v) {
  int *p = keep(&i);
  int off = i << 2;
  (void)p;
  int *q = (int *)(b + off);
  return v ^ *q;
}

/* Plain parameter and an unrelated store between SHL and ADD. */
N int g_unrelated(int *arr, int i, int v) {
  int off = i << 2;
  arr[15] = v;
  int *q = arr + (off / 4);
  return v ^ *q;
}

int main(void) {
  printf("%d\n", f((char *)a, 1, 5));
  printf("%d\n", f_call((char *)a, 1, 5));
  printf("%d\n", f_local((char *)a, 2, 7));
  printf("%d\n", g_local((char *)a, 3, 4));
  printf("%d\n", g_param((char *)a, 4, 6));
  printf("%d\n", g_unrelated(a, 2, 9));
  return 0;
}
