// tcc: no-ccompat
/*
 *  TCC IR - dead_local_slot: a no-escape view argument through a named
 *  view variable
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 */

/* With -fyasc-facts, dead_local_slot treats a view argument as a tame
 * use and deletes the stores to the array, but the read of the object
 * at the call was not recorded when the argument reached the call as
 * an lval VAR read (q's address taken, so q stays a VAR).  The direct
 * &a[0] and plain-q forms, and the conditional forms, are neighbours
 * that were already right. */
#pragma yasc

int printf(const char *fmt, ...);

__attribute__((noinline)) static int sum2(const int *view p)
{
  return p[0] + p[1];
}

__attribute__((noinline)) static int f_direct(int k)
{
  int a[2] = undefined;
  a[0] = k;
  a[1] = 2 * k;
  return sum2(&a[0]);
}

__attribute__((noinline)) static int f_view(int k)
{
  int a[2] = undefined;
  a[0] = k;
  a[1] = 2 * k;
  const int *view q = &a[0];
  return sum2(q);
}

__attribute__((noinline)) static int f_addr_taken(int k)
{
  int a[2] = undefined;
  a[0] = k;
  a[1] = 2 * k;
  const int *view q = &a[0];
  const int *view *pp = &q;
  (void)pp;
  return sum2(q);
}

__attribute__((noinline)) static int f_two_calls(int k)
{
  int a[2] = undefined;
  a[0] = k;
  a[1] = 2 * k;
  const int *view q = &a[0];
  int r1 = sum2(q);
  const int *view *pp = &q;
  (void)pp;
  a[1] = 4;
  return r1 + sum2(q);
}

__attribute__((noinline)) static int f_cond(int k)
{
  int a[2] = undefined;
  a[0] = k;
  a[1] = 2 * k;
  const int *view q;
  if (k > 0)
    q = &a[0];
  else
    q = &a[0];
  return sum2(q);
}

__attribute__((noinline)) static int f_cond_diff(int k)
{
  int a[2] = undefined;
  int b[2] = undefined;
  a[0] = k;
  a[1] = 2 * k;
  b[0] = 10;
  b[1] = 20;
  const int *view q;
  if (k > 0)
    q = &a[0];
  else
    q = &b[0];
  return sum2(q);
}

int main(void)
{
  printf("direct %d\n", f_direct(5));
  printf("view %d\n", f_view(5));
  printf("addr_taken %d\n", f_addr_taken(5));
  printf("two_calls %d\n", f_two_calls(5));
  printf("cond %d\n", f_cond(5));
  printf("cond_diff %d\n", f_cond_diff(5));
  printf("cond_diff_neg %d\n", f_cond_diff(-1));
  return 0;
}
