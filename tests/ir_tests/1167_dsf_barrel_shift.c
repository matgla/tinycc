#include <stdio.h>

/* Reproducer: then-arm stores via base+i, else-arm via base+(i<<1),
 * load via base+(i<<1). With i=4, j=1 the arms write a[5] and a[9];
 * a then-arm store must not forward to the load from a[9]. */
__attribute__((noinline))
int f_mixed(int c, char *base, int i, int j) {
  char *p = base + i;
  char *q = base + (i << 1);
  if (c) {
    ((int *)p)[j] = 11;
  } else {
    ((int *)q)[j] = 11;
  }
  return ((int *)q)[j];
}

/* Same address on both arms (both shifted): forwarding is correct. */
__attribute__((noinline))
int f_both_shifted(int c, char *base, int i, int j) {
  char *q = base + (i << 1);
  if (c) {
    ((int *)q)[j] = 11;
  } else {
    ((int *)q)[j] = 11;
  }
  return ((int *)q)[j];
}

/* Same address on both arms (both unshifted): forwarding is correct. */
__attribute__((noinline))
int f_both_unshifted(int c, char *base, int i, int j) {
  char *p = base + i;
  if (c) {
    ((int *)p)[j] = 11;
  } else {
    ((int *)p)[j] = 11;
  }
  return ((int *)p)[j];
}

/* Both arms store unshifted, load is shifted: no forwarding. */
__attribute__((noinline))
int f_unshifted_arms_shifted_load(int c, char *base, int i, int j) {
  char *p = base + i;
  char *q = base + (i << 1);
  if (c) {
    ((int *)p)[j] = 11;
  } else {
    ((int *)p)[j] = 11;
  }
  return ((int *)q)[j];
}

/* Different shift amounts on the two arms: LSL #1 vs LSL #2. */
__attribute__((noinline))
int f_shift_amounts(int c, char *base, int i, int j) {
  char *p = base + (i << 1);
  char *q = base + (i << 2);
  if (c) {
    ((int *)p)[j] = 11;
  } else {
    ((int *)q)[j] = 11;
  }
  return ((int *)q)[j];
}

/* Shifted operand written first: (i<<1)+base vs base+i. */
__attribute__((noinline))
int f_shifted_first(int c, char *base, int i, int j) {
  char *p = (i << 1) + base;
  char *q = base + i;
  if (c) {
    ((int *)p)[j] = 11;
  } else {
    ((int *)q)[j] = 11;
  }
  return ((int *)q)[j];
}

static void reset(int *a, int n) {
  for (int k = 0; k < n; k++)
    a[k] = 0;
  a[2] = 77;
}

int main(void) {
  int a[16];
  reset(a, 16);
  printf("%d\n", f_mixed(1, (char *)a, 4, 1));
  reset(a, 16);
  printf("%d\n", f_mixed(0, (char *)a, 4, 1));
  reset(a, 16);
  printf("%d\n", f_both_shifted(1, (char *)a, 4, 1));
  reset(a, 16);
  printf("%d\n", f_both_shifted(0, (char *)a, 4, 1));
  reset(a, 16);
  printf("%d\n", f_both_unshifted(1, (char *)a, 4, 1));
  reset(a, 16);
  printf("%d\n", f_both_unshifted(0, (char *)a, 4, 1));
  reset(a, 16);
  printf("%d\n", f_unshifted_arms_shifted_load(1, (char *)a, 4, 1));
  reset(a, 16);
  printf("%d\n", f_unshifted_arms_shifted_load(0, (char *)a, 4, 1));
  reset(a, 16);
  printf("%d\n", f_shift_amounts(1, (char *)a, 4, 1));
  reset(a, 16);
  printf("%d\n", f_shift_amounts(0, (char *)a, 4, 1));
  reset(a, 16);
  printf("%d\n", f_shifted_first(1, (char *)a, 4, 1));
  reset(a, 16);
  printf("%d\n", f_shifted_first(0, (char *)a, 4, 1));
  return 0;
}
