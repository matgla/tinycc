#include <stdio.h>

static __attribute__((noinline)) void f(int v)
{
  _BitInt(1) unsigned u1 = v;
  _BitInt(12) unsigned a = v;
  _BitInt(40) unsigned b = v;
  _BitInt(12) signed c = -5;
  printf("%u %u %llu %d\n", (unsigned)u1, (unsigned)a, (unsigned long long)b, (int)c);
}

int main(void)
{
  f(5000);
  return 0;
}
