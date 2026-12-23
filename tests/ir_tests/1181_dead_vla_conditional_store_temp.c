/* Regression for the dead-VLA conditional-store report.  The conditional
 * result is multiply defined in the two arms; it must not be tainted as a
 * single TEMP definition by dead_vla_struct. */
#include <stdio.h>

int g_t5[4];
__attribute__((noinline)) void f_t5(int n, int c)
{
  int a[n];
  *(c ? a + 1 : g_t5) = 5;
}

int g_t6[4], h_t6[4];
__attribute__((noinline)) void f_t6(int n, int c, int i)
{
  int a[n];
  *(c ? g_t6 + i : a + i) = 5;
}

__attribute__((noinline)) void f_u4(int n, int c, int *p)
{
  int a[n];
  *(c ? p : a + 1) = 5;
  a[0] = 1;
}

/* The same shapes with the VLA arm on the other side of the conditional. */
int g_t5r[4];
__attribute__((noinline)) void f_t5r(int n, int c)
{
  int a[n];
  *(c ? g_t5r : a + 1) = 5;
}

int g_t6r[4];
__attribute__((noinline)) void f_t6r(int n, int c, int i)
{
  int a[n];
  *(c ? a + i : g_t6r + i) = 5;
}

__attribute__((noinline)) void f_u4r(int n, int c, int *p)
{
  int a[n];
  *(c ? a + 1 : p) = 5;
  a[0] = 1;
}

int main(void)
{
  f_t5(4, 0); printf("%d\n", g_t5[0]);
  f_t5(4, 1); printf("%d\n", g_t5[0]);
  f_t6(4, 1, 2); printf("%d\n", g_t6[2]);
  f_t6(4, 0, 1); printf("%d\n", g_t6[1]);
  int z = 0;
  f_u4(4, 1, &z); printf("%d\n", z);

  f_t5r(4, 0); printf("%d\n", g_t5r[0]);
  f_t5r(4, 1); printf("%d\n", g_t5r[0]);
  f_t6r(4, 1, 1); printf("%d\n", g_t6r[1]);
  f_t6r(4, 0, 2); printf("%d\n", g_t6r[2]);
  z = 0; f_u4r(4, 0, &z); printf("%d\n", z);
  z = 0; f_u4r(4, 1, &z); printf("%d\n", z);
  return 0;
}
