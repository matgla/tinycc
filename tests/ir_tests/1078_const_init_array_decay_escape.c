#include <stdio.h>
#include <string.h>

typedef int v4 __attribute__((vector_size(16)));

__attribute__((noinline)) void w(int *p, int x)
{
  p[1] = x;
}

/* Decay through a cast: the address escapes, then arr[0] is folded. */
__attribute__((noinline)) void t(int x)
{
  v4 arr[1] = {{1, 2, 3, 4}};
  w((int *)arr, x);
  v4 r = arr[0] + arr[0];
  printf("%d %d\n", r[0], r[1]);
}

/* Implicit decay of a plain int array, read back through a vector cast. */
__attribute__((noinline)) void u(int x)
{
  int a[4] = {1, 2, 3, 4};
  w(a, x);
  v4 r = *(v4 *)a + *(v4 *)a;
  printf("%d %d\n", r[0], r[1]);
}

/* Decay as memcpy's destination. */
__attribute__((noinline)) void m(void)
{
  v4 arr[1] = {{1, 2, 3, 4}};
  v4 src = {9, 9, 9, 9};
  memcpy(arr, &src, sizeof arr);
  v4 r = arr[0] * arr[0];
  printf("%d %d\n", r[0], r[1]);
}

/* Decay stored in a pointer variable, then written through it. */
__attribute__((noinline)) void via_ptr(int x)
{
  int a[4] = {1, 2, 3, 4};
  int *p = a;
  p[1] = x;
  v4 r = *(v4 *)a + *(v4 *)a;
  printf("%d %d\n", r[0], r[1]);
}

/* Control: &arr[0] goes through gaddrof and was already correct. */
__attribute__((noinline)) void ctrl(int x)
{
  v4 arr[1] = {{1, 2, 3, 4}};
  w((int *)&arr[0], x);
  v4 r = arr[0] + arr[0];
  printf("%d %d\n", r[0], r[1]);
}

/* Neighbouring behaviour: a read-only decay still folds correctly. */
__attribute__((noinline)) void readonly(void)
{
  v4 arr[1] = {{1, 2, 3, 4}};
  v4 r = arr[0] + arr[0];
  printf("%d %d\n", r[0], r[1]);

  int a[4] = {1, 2, 3, 4};
  v4 s = *(v4 *)a + *(v4 *)a;
  printf("%d %d\n", s[0], s[1]);
}

int main(void)
{
  t(50);
  u(9);
  m();
  via_ptr(9);
  ctrl(50);
  readonly();
  return 0;
}
