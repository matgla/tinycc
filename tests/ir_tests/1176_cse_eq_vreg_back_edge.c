#include <stdio.h>

#define NI __attribute__((noinline))

NI int param_add(int x, int n)
{
  int a = x + 1;
  int c = 0, i = 0;
  do {
    int b = x + 1;
    if (a == b) c++;
    x++;
  } while (++i < n);
  return c;
}

NI int goto_mul(int x, int n)
{
  int a = x * 3;
  int c = 0, i = 0;
loop:
  int b = x * 3;
  if (a == b) c++;
  x++;
  if (++i < n) goto loop;
  return c;
}

NI int local_add(int n)
{
  int x = n * 7;
  int a = x + 1;
  int c = 0, i = 0;
  do {
    int b = x + 1;
    if (a == b) c++;
    x++;
  } while (++i < n);
  return c;
}

NI int relational(int x, int y, int n)
{
  int a = x < y;
  int c = 0, i = 0;
  do {
    int b = x < y;
    if (a == b) c++;
    x++;
  } while (++i < n);
  return c;
}

/* The second comparison is dominated by the first in one iteration, but the
 * first expression was computed before the loop and x changes on the back-edge. */
NI int redundant_zero(int x, int n)
{
  int a = x + 1;
  int c = 0, i = 0;
  do {
    int b = x + 1;
    if (b == 0) {
      if (a == 0) c++;
    }
    x++;
  } while (++i < n);
  return c;
}

NI int same_def_zero(int n, int trips)
{
  int x = n;
  int a = x;
  int c = 0, i = 0;
  do {
    int b = x;
    if (b == 0) {
      if (a == 0) c++;
    }
    x++;
  } while (++i < trips);
  return c;
}

int main(void)
{
  printf("%d %d %d %d %d %d\n", param_add(3, 5), goto_mul(3, 5),
         local_add(5), relational(3, 4, 5), redundant_zero(-2, 5),
         same_def_zero(-1, 5));
  return 0;
}
