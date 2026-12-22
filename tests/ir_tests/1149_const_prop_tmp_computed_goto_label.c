/* Regression for constants kept across labels reachable only by computed goto. */
#include <stdio.h>
#define NI __attribute__((noinline))

/* The report's loop: the back edge reaches L after x has been redefined. */
NI int loop_float(int n)
{
  static void *t[2];
  float a = 1.5f;
  int x, k = 0;
  t[0] = &&L;
  t[1] = &&E;
  x = a;
L:
  if (x == 1) k += 10; else k += 1;
  x = n + 5;
  n--;
  goto *t[n <= 0];
E:
  return k;
}

/* The same back-edge shape without the float conversion. */
NI int loop_int(int n)
{
  static void *t[2];
  int x = 1, k = 0;
  t[0] = &&L;
  t[1] = &&E;
L:
  if (x == 1) k += 10; else k += 1;
  x = n + 5;
  n--;
  goto *t[n <= 0];
E:
  return k;
}

/* A computed goto can also skip the definition on the fall-through path. */
NI int skip_definition(int n)
{
  static void *t[2];
  int x = 1, k = 0;
  t[0] = &&L;
  t[1] = &&E;
  if (n)
    goto *t[0];
  x = 2;
L:
  if (x == 1) k += 10; else k += 1;
  goto *t[1];
E:
  return k;
}

int main(void)
{
  printf("%d %d\n", loop_float(3), loop_float(1));
  printf("%d %d\n", loop_int(3), loop_int(1));
  printf("%d %d\n", skip_definition(0), skip_definition(1));
  return 0;
}
