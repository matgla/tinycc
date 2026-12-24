/* docs/bugs known-bits-*: a fact about a local survived a write the pass did
 * not see, or a store the program reads was dropped. */
#include <limits.h>
#include <stdio.h>
#include <string.h>

#define NI __attribute__((noinline))

int *gp;
NI void h(int i)
{
  if (gp)
    *gp = 100 + i;
}

/* The address escapes later in the loop than the call that writes through it. */
NI int escape_later(int x, int n)
{
  int a[2];
  int r = 0;
  a[0] = x;
  for (int i = 0; i < n; i++)
  {
    a[1] = 5;
    h(i);
    if (a[1] == x)
      r += 1;
    else
      r += 10;
    gp = &a[1];
  }
  gp = 0;
  return r + a[0];
}

int sink;
NI void g(int x) { sink = x; }

/* A label reached by a computed goto joins two values of s.e. */
NI int computed_goto(int x, int sel)
{
  struct S
  {
    int e;
    int pad;
  } s;
  int r = 0;
  void *tbl[2];
  tbl[0] = &&L;
  tbl[1] = &&L;
  if (sel)
  {
    s.e = x;
    goto *tbl[0];
  }
  s.e = x | INT_MIN;
L:
  g(x);
  if (s.e < 0)
    r = 1;
  return r;
}

int g9 = 9;
NI void change(int **pp) { *pp = &g9; }

/* p's address is taken: what it pointed to before the call is stale. */
NI int stale_var_addr(int x)
{
  int a[2];
  int *p = &a[1];
  change(&p);
  a[1] = 5;
  a[0] = x;
  if (*p == x)
    return 1;
  return a[0] + a[1];
}

#define INIT                                                                                                           \
  int a[8] = {1, 2, 3, 4, 5, 6, 7, 8};                                                                                 \
  int *p = &a[3]

/* Writes through a pointer below the address it was derived from. */
NI int clear_below(int k, int n)
{
  INIT;
  int *q = p - k;
  memset(q, 0, n);
  return a[2];
}
NI int index_below(int k)
{
  INIT;
  p[-k] = 9;
  return a[2];
}
NI int store_below(int k)
{
  INIT;
  *(p - k) = 11;
  return a[2];
}
NI int loop_below(int n)
{
  INIT;
  for (int i = 0; i < n; i++)
    p[-i] = 40 + i;
  return a[1] + a[3];
}
NI int copy_below(int k, const int *s)
{
  INIT;
  memcpy(p - k, s, 8);
  return a[1] + a[2];
}
/* ... and past the next address taken in the same array. */
NI int index_above(int k)
{
  int a[8] = {1, 2, 3, 4, 5, 6, 7, 8};
  int *p = &a[1], *q = &a[2];
  p[k] = 70;
  return a[5] + *q;
}

int main(void)
{
  int s[2] = {50, 60};
  printf("%d %d\n", escape_later(5, 3), escape_later(101, 3));
  printf("%d %d %d %d\n", computed_goto(0, 1), computed_goto(0, 0), computed_goto(-5, 1), computed_goto(7, 0));
  printf("%d %d %d\n", stale_var_addr(9), stale_var_addr(5), stale_var_addr(1));
  printf("%d %d %d\n", clear_below(1, 8), index_below(1), store_below(1));
  printf("%d %d %d\n", loop_below(3), copy_below(2, s), index_above(4));
  return 0;
}
