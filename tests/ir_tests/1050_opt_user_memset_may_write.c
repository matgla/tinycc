#include <stdio.h>
#include <stddef.h>

struct UmS
{
  int a, b, c, d, e, f, i, j;
};
static struct UmS um_g = {1, 2, 3, 4, 5, 6, 7, 8};

__attribute__((noinline)) static void *memset(void *dst, int c, size_t n)
{
  unsigned char *p = (unsigned char *)dst;
  for (size_t k = 0; k < n; k++)
    p[k] = (unsigned char)c;
  um_g.i = 99;
  return dst;
}

__attribute__((noinline)) int um_test(int idx)
{
  struct UmS x;
  unsigned char buf[8];
  x = um_g;
  memset(buf, idx, 8);
  int u = um_g.i;
  if (x.i != u)
    return buf[0] + x.i;
  return 0;
}

int main(void)
{
  printf("%d\n", um_test(1));
  return 0;
}
