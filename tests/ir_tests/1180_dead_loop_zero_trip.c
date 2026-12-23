#include <stdio.h>

__attribute__((noinline)) int equal_gt(unsigned x)
{
  unsigned b = 7 + ((x ^ x) & 3);
  unsigned i = 7;
  int a = 5;
  while (i > b) { a = 9; i = i - 1; }
  return a;
}

__attribute__((noinline)) int unsigned_f(unsigned x)
{
  unsigned b = 0xffffffffu - ((x ^ x) & 3);
  unsigned i = 7;
  int a = 5;
  while (i > b) { a = 9; i = i - 1; }
  return a;
}

__attribute__((noinline)) int unsigned_g(unsigned x)
{
  unsigned b = 7 + ((x ^ x) & 3);
  unsigned i = 0xfffffff0u;
  int a = 5;
  while (i < b) { a = 9; i = i + 1; }
  return a;
}

__attribute__((noinline)) int equal_ge(unsigned x)
{
  unsigned b = 7 + ((x ^ x) & 3);
  unsigned i = 7;
  int a = 5;
  while (i >= b) { a = 9; i = i - 1; }
  return a;
}

__attribute__((noinline)) int equal_le(unsigned x)
{
  unsigned b = 7 + ((x ^ x) & 3);
  unsigned i = 7;
  int a = 5;
  while (i <= b) { a = 9; i = i + 1; }
  return a;
}

__attribute__((noinline)) int literal_gt(unsigned x)
{
  unsigned i = 7;
  int a = 5;
  while (i > 7) { a = 9; i = i - 1; }
  return a + (int)(x - x);
}

__attribute__((noinline)) int literal_high(unsigned x)
{
  unsigned i = 0xfffffff0u;
  int a = 5;
  while (i < 7) { a = 9; i = i + 1; }
  return a + (int)(x - x);
}

int main(void)
{
  printf("%d\n", equal_gt(3));
  printf("%d %d\n", unsigned_f(3), unsigned_g(3));
  printf("%d %d\n", equal_ge(3), equal_le(3));
  printf("%d %d\n", literal_gt(3), literal_high(3));
  return 0;
}
