#include <stdio.h>
#define N __attribute__((noinline))
N int f(char *a, int i, int n) {
  int s = 0;
  int off = i << 2;
  do {
    int *q = (int *)(a + off);
    s = s * 10 + (n ^ *q);
    a += 4;
    i++;
  } while (--n);
  return s + i;
}
N int g(char *a, int i, int n) {
  /* off recomputed each iteration: the indexed form is valid here. */
  int s = 0;
  do {
    int off = i << 2;
    int *q = (int *)(a + off);
    s = s * 10 + (n ^ *q);
    a += 4;
    i++;
  } while (--n);
  return s + i;
}
N int h(char *a, int i, int n) {
  /* index never changes in the loop: the indexed form is valid here. */
  int s = 0;
  int off = i << 2;
  while (n--) {
    int *q = (int *)(a + off);
    s = s * 10 + (n ^ *q);
    a += 4;
  }
  return s + i;
}
int a[8] = {1, 2, 3, 4, 5, 6, 7, 8};
int main(void) {
  printf("%d\n", f((char *)a, 1, 3));
  printf("%d\n", g((char *)a, 1, 3));
  printf("%d\n", h((char *)a, 2, 3));
  return 0;
}
