#include <stdio.h>

/* The dead VLA leaves NOPs around the label in the regular-goto case.  The
 * computed-goto case is the same shape with an IJUMP-only entry to lab. */
__attribute__((noinline)) int computed(int n, int c)
{
  int x = 5;
  int *pa = 0;
  void *volatile tbl[2];
  int r = 0, k = 0;
  int dead[n];
  int a[n];
  tbl[0] = &&lab;
  tbl[1] = &&out;
  {
lab:
    (void)(c + 1);
    pa = a;
    r += (pa == &x) ? 100 : 1;
    if (k == 0) {
      k = 1;
      pa = &x;
      goto *tbl[0];
    }
  }
out:
  return r;
}

__attribute__((noinline)) int regular(int n, int c)
{
  int x = 5;
  int *pa = 0;
  int r = 0, k = 0;
  int dead[n];
  int a[n];
  {
lab:
    (void)(c + 1);
    pa = a;
    r += (pa == &x) ? 100 : 1;
    if (k == 0) {
      k = 1;
      pa = &x;
      goto lab;
    }
  }
  return r;
}

/* No control flow enters between SP_SAVE and LOAD; forwarding is safe here. */
__attribute__((noinline)) int plain(int n)
{
  int *pa = 0;
  int s = 0;
  int a[n];
  for (int i = 0; i < n; i++) {
    pa = a;
    s += (i == 0) ? (pa == a) : 0;
  }
  return s;
}

int main(void)
{
  printf("%d %d %d\n", computed(4, 0), regular(4, 0), plain(4));
  return 0;
}
