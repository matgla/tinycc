#include <stdio.h>

/* Index redefined after the stores: the merge load reads p[k+1], not p[k]. */
__attribute__((noinline)) int f_idx(int *p, int k, int c) {
  if (c > 3) { p[k] = 5; k++; } else { p[k] = 5; k++; }
  return p[k] + c;
}

/* Index incremented only in one arm after its store. */
__attribute__((noinline)) int f_one_arm(int *p, int k, int c) {
  if (c > 3) { p[k] = 5; k++; } else { p[k] = 5; }
  return p[k] + c;
}

/* No increment after the stores: forwarding is correct here. */
__attribute__((noinline)) int f_plain(int *p, int k, int c) {
  if (c > 3) { p[k] = 5; } else { p[k] = 5; }
  return p[k] + c;
}

/* Increment before the stores in both arms: store and load use the same
 * incremented index, so forwarding is correct here. */
__attribute__((noinline)) int f_inc_before(int *p, int k, int c) {
  if (c > 3) { k++; p[k] = 5; } else { k++; p[k] = 5; }
  return p[k] + c;
}

/* Scaled (STORE via ADD of a shifted index) form of the redefined case. */
__attribute__((noinline)) int f_scaled(int *p, int k, int c) {
  if (c > 3) { p[k] = 5; k++; } else { p[k] = 5; k++; }
  return p[k] + c;
}

static void reset(int *a)
{
  for (int i = 0; i < 8; i++) a[i] = 100 + i;
}

int main(void)
{
  int a[8];
  for (int c = 0; c < 8; c += 5) {
    reset(a);
    printf("%d\n", f_idx(a, 2, c));
    reset(a);
    printf("%d\n", f_one_arm(a, 2, c));
    reset(a);
    printf("%d\n", f_plain(a, 2, c));
    reset(a);
    printf("%d\n", f_inc_before(a, 2, c));
    reset(a);
    printf("%d\n", f_scaled(a, 2, c));
  }
  return 0;
}
