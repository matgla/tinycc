#include <stdio.h>
#include <stddef.h>

typedef int aligned __attribute__((aligned));

static void nested_case(void)
{
  aligned jj;
  void bar(void)
  {
    jj = -20;
  }
  jj = 0;
  bar();
  printf("nested jj=%d mod=%ld\n", jj, (long)((ptrdiff_t)&jj & 7));
  *(&jj) = 20;
  printf("nested2 jj=%d mod=%ld\n", jj, (long)((ptrdiff_t)&jj & 7));
}

static void decl_attr_case(void)
{
  char c = 'a';
  int __attribute__((aligned(8))) x;
  x = 7;
  printf("decl x=%d mod=%ld c=%d\n", x, (long)((ptrdiff_t)&x & 7), c);
}

static void alignas_case(void)
{
  char c = 'b';
  _Alignas(8) int z;
  z = 9;
  printf("alignas z=%d mod=%ld c=%d\n", z, (long)((ptrdiff_t)&z & 7), c);
}

static void typedef_case(void)
{
  char c = 'c';
  aligned y;
  y = 11;
  printf("typedef y=%d mod=%ld c=%d\n", y, (long)((ptrdiff_t)&y & 7), c);
}

int main(void)
{
  nested_case();
  decl_attr_case();
  alignas_case();
  typedef_case();
  return 0;
}
