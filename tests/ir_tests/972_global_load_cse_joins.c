/* Global scalar reads folded into compare / ALU / indexed-load operands are
 * exposed as loads (ssa:sym_loads) and reused down the dominator tree and
 * across joins no path into which can change them (ssa:load_cse).  Every case
 * here has a write the reuse must respect: a store through a pointer that
 * aliases the global, a call on one arm of a diamond, a store to the same
 * global on one arm, a neighbouring global stored by address arithmetic,
 * volatile reads, and narrow globals. */
#include <stdio.h>

int i, cost, dist, n = 100;
int tab[16] = {5, 7, 9, 2, 7, 1, 8, 7, 3, 3, 9, 0, 7, 4, 6, 7};
int other[16];
int pair[2];
volatile int vg;
short sg = -3;
unsigned char cg = 200;
int *alias_p;

__attribute__((noinline)) void touch(void) { i += 100; }
__attribute__((noinline)) void bump_cost(void) { cost++; }

__attribute__((noinline)) int loop_counter_global(void)
{
  int s = 0;
  for (i = 0; i < 16; i++) {
    if ((cost = tab[i]) != 7) {
      if (other[i] == 3 || other[i] > cost)
        s += other[i] + i;
    }
  }
  return s + i;
}

__attribute__((noinline)) int store_through_alias(int k)
{
  int a = i + k;
  *alias_p = 41; /* alias_p == &i */
  return a + i;  /* must see 41 */
}

__attribute__((noinline)) int call_on_one_arm(int c)
{
  int a = i;
  if (c)
    touch();
  else
    a += 1;
  return a + i; /* i changed on one path */
}

__attribute__((noinline)) int store_on_one_arm(int c)
{
  int a = cost * 3;
  if (c)
    cost = 11;
  else
    dist = 13; /* another global: cost survives this arm */
  return a + cost + dist;
}

__attribute__((noinline)) int other_global_store_keeps(int c)
{
  int a = cost + dist;
  if (c)
    other[3] = 99; /* array element of another object */
  return a + cost + dist + other[3];
}

__attribute__((noinline)) int neighbour_store(int c)
{
  int a = pair[1];
  int *p = &pair[0];
  if (c)
    p[1] = 77; /* writes pair[1] by address arithmetic */
  return a + pair[1];
}

__attribute__((noinline)) int volatile_reads(void)
{
  int a = vg;
  int b = vg;
  return a * 10 + b;
}

__attribute__((noinline)) int narrow_reads(int c)
{
  int a = sg + cg;
  if (c)
    sg = -7;
  return a + sg + cg;
}

__attribute__((noinline)) int index_by_global(int c)
{
  int s = tab[i & 15];
  if (c)
    i++;
  s += tab[i & 15];
  if (c)
    bump_cost();
  return s + tab[i & 15] + cost;
}

int main(void)
{
  for (int k = 0; k < 16; k++)
    other[k] = (k * 5) % 7;
  int r = loop_counter_global();
  printf("%d %d %d\n", r, i, cost);
  alias_p = &i;
  i = 5;
  r = store_through_alias(3);
  printf("%d %d\n", r, i);
  i = 2;
  r = call_on_one_arm(1);
  printf("%d", r);
  r = call_on_one_arm(0);
  printf(" %d\n", r);
  cost = 4;
  dist = 1;
  printf("%d", store_on_one_arm(1));
  cost = 4;
  printf(" %d\n", store_on_one_arm(0));
  r = other_global_store_keeps(0);
  printf("%d", r);
  r = other_global_store_keeps(1);
  printf(" %d\n", r);
  pair[1] = 5;
  printf("%d", neighbour_store(0));
  printf(" %d\n", neighbour_store(1));
  vg = 3;
  printf("%d\n", volatile_reads());
  printf("%d", narrow_reads(0));
  printf(" %d\n", narrow_reads(1));
  i = 14;
  cost = 0;
  printf("%d", index_by_global(0));
  r = index_by_global(1);
  printf(" %d %d %d\n", r, i, cost);
  return 0;
}
