/* docs/bugs/ivsr-postinc-copy-index-reads-new-counter.md:
 * find_derived_ivs takes the index of a LOAD_INDEXED/STORE_INDEXED as the
 * counter when the index is a copy T0 = V1 of it, without checking that the
 * counter is not updated between the copy and the use.  For a[i++] the copy
 * is made BEFORE the counter's update and the access reads the OLD value, but
 * the driver computes use_after_def from instruction order alone, starts the
 * pointer one stride ahead and every access reads one element too far. */
#include <stdio.h>

__attribute__((noinline)) int f(int *a, int n)
{
  int s = 0;
  int i = 0;
  while (i < n) {
    s += a[i++];
  }
  return s;
}

/* Same copy-before-update shape with a second, offset access (the report's
 * second program: `int x = a[i++]; b[i-2] = x;`, i from 1). */
__attribute__((noinline)) int g(int *a, int *b, int n)
{
  int s = 0;
  int i = 1;
  while (i < n) {
    int x = a[i++];
    b[i-2] = x;
    s += x + b[i-2];
  }
  return s;
}

/* A plain walk with the update in the for header: the copy (if any) is made
 * after the update, so the pointer walk is correct and must stay. */
__attribute__((noinline)) int h(int *a, int n)
{
  int s = 0;
  for (int i = 0; i < n; i++)
    s += a[i];
  return s;
}

/* The copy is made AFTER the counter's update inside the body: the use reads
 * the updated value, the walk is correct and must stay. */
__attribute__((noinline)) int h2(int *a, int n)
{
  int s = 0;
  int i = 0;
  while (i < n) {
    i++;
    s += a[i];
  }
  return s;
}

int main(void)
{
  int a[40], b[40];
  for (int k = 0; k < 40; k++) { a[k] = k*3+1; b[k] = 0; }
  printf("%d\n", f(a, 20));
  printf("%d\n", g(a, b, 20));
  printf("%d\n", h(a, 20));
  printf("%d\n", h2(a, 20));
  return 0;
}