#include <stdio.h>

enum __attribute__((__mode__(__QI__))) E { A, B };
struct S { enum E a, b; };

int main(void)
{
  printf("%d %d\n", (int)sizeof(enum E), (int)sizeof(struct S));
  return 0;
}
