#include <stdio.h>

__attribute__((noinline)) _Complex int mk(int a, int b)
{
  _Complex int z;
  __real__ z = a;
  __imag__ z = b;
  return z;
}

__attribute__((noinline)) int t_lval(_Complex int x, int a, int b)
{
  return x == mk(a, b);
}

__attribute__((noinline)) int t3(int s, _Complex int x, _Complex int y, int a, int b)
{
  return (s ? x : y) == mk(a, b);
}

__attribute__((noinline)) int t_rhs(int s, _Complex int x, _Complex int y, int a, int b)
{
  return mk(a, b) == (s ? x : y);
}

__attribute__((noinline)) int t_ne(int s, _Complex int x, _Complex int y, int a, int b)
{
  return (s ? x : y) != mk(a, b);
}

__attribute__((noinline)) int t_const_lhs(int s, _Complex int x)
{
  return (s ? x : 5 + 6i) == mk(5, 6);
}

__attribute__((noinline)) int t_const_rhs(int s, _Complex int x)
{
  return (s ? 5 + 6i : x) == mk(5, 6);
}

__attribute__((noinline)) int t_call(int s)
{
  return (s ? mk(1, 2) : mk(3, 4)) == mk(3, 4);
}

__attribute__((noinline)) int t_ptr(int s, _Complex int *p, _Complex int *q)
{
  return (s ? *p : *q) == mk(7, 8);
}

int main(void)
{
  _Complex int x, y;
  __real__ x = 5; __imag__ x = 6;
  __real__ y = 7; __imag__ y = 8;

  printf("%d\n", t_lval(x, 5, 6));
  printf("%d\n", t_lval(x, 5, 9));
  printf("%d\n", t3(1, x, x, 5, 6));
  printf("%d\n", t3(0, x, x, 5, 9));
  printf("%d\n", t3(1, x, y, 7, 8));
  printf("%d\n", t3(0, x, y, 7, 8));
  printf("%d\n", t3(1, x, y, 5, 8));
  printf("%d\n", t3(0, x, y, 5, 6));
  printf("%d\n", t_rhs(1, x, y, 5, 6));
  printf("%d\n", t_rhs(0, x, y, 5, 6));
  printf("%d\n", t_rhs(0, x, y, 7, 9));
  printf("%d\n", t_ne(1, x, x, 5, 6));
  printf("%d\n", t_ne(0, x, x, 5, 9));
  printf("%d\n", t_ne(0, x, y, 7, 8));
  printf("%d\n", x == mk(5, 6));
  printf("%d\n", x == mk(5, 9));
  printf("%d\n", mk(5, 6) == x);
  printf("%d\n", t_const_lhs(1, x));
  printf("%d\n", t_const_lhs(0, x));
  printf("%d\n", t_const_lhs(0, y));
  printf("%d\n", t_const_rhs(1, y));
  printf("%d\n", t_const_rhs(0, x));
  printf("%d\n", t_const_rhs(0, y));
  printf("%d\n", t_call(1));
  printf("%d\n", t_call(0));
  printf("%d\n", t_ptr(1, &x, &y));
  printf("%d\n", t_ptr(0, &x, &y));
  return 0;
}
