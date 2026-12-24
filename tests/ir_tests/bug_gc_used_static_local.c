/* docs/bugs: gc-drops-used-static-local */
#include <stdio.h>
extern const int __start_myset[], __stop_myset[];
static int dead;
void reg(int v)
{
  static const int entry __attribute__((section("myset"), used)) = 7;
  (void)v;
}
static inline void never_called(void)
{
  static const int entry2 __attribute__((section("myset"), used)) = 5;
}
void reg2(void)
{
  {
    static int entry3 __attribute__((section("myset"), used)) = 30;
  }
}
int main(void)
{
  const int *volatile b = __start_myset, *volatile e = __stop_myset;
  const int *p;
  int n = 0, s = 0;
  reg(1);
  for (p = b; p != e; p++)
  {
    n++;
    s += *p;
  }
  printf("%d %d\n", n, s);
  return 0;
}
