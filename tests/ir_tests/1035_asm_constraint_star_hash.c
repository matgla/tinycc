#include <stdio.h>

__attribute__((noinline)) static int add_one(int x)
{
  int r = x;
  __asm__ volatile("" : "+r"(r) : "*r"(x));
  return r + 1;
}

__attribute__((noinline)) static int hash_alt(int x)
{
  int r = 0;
  __asm__ volatile("mov %0, %1" : "=r"(r) : "#m,r"(x));
  return r;
}

__attribute__((noinline)) static int star_pref_first(int x)
{
  int r = 0;
  __asm__ volatile("mov %0, %1" : "=r"(r) : "*r#foo,r"(x));
  return r;
}

int main(void)
{
  printf("%d %d %d\n", add_one(41), hash_alt(7), star_pref_first(9));
  return 0;
}
