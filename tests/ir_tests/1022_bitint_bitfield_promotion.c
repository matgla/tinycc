#include <stdio.h>

struct S {
  unsigned _BitInt(12) a : 12;
  _BitInt(12) b : 12;
  unsigned _BitInt(20) c : 12;
  _BitInt(40) d : 40;
  unsigned _BitInt(40) e : 40;
};

__attribute__((noinline)) static void run(const struct S *s, _BitInt(4) one)
{
  printf("%d\n", (int)(s->a - one));
  printf("%d\n", _Generic(s->a + one, unsigned _BitInt(12): 1, int: 2, default: 3));
  printf("%d\n", (int)sizeof(s->a + one));
  printf("%d\n", _Generic(s->b + one, _BitInt(12): 1, int: 2, default: 3));
  printf("%d\n", (int)(s->c - 10));
  printf("%d\n", _Generic(+s->a, unsigned _BitInt(12): 1, int: 2, default: 3));
  printf("%d\n", _Generic(-s->b, _BitInt(12): 1, int: 2, default: 3));
  printf("%d\n", _Generic(~s->a, unsigned _BitInt(12): 1, int: 2, default: 3));
  printf("%d\n", _Generic(s->a, unsigned _BitInt(12): 1, int: 2, default: 3));
  printf("%d\n", _Generic(s->d + one, _BitInt(40): 1, long long: 2, default: 3));
  printf("%d\n", _Generic(s->e + one, unsigned _BitInt(40): 1, unsigned long long: 2, default: 3));
  printf("%u %u %u\n", (unsigned)+s->a, (unsigned)(-s->a), (unsigned)(~s->a));
  printf("%d %d %d\n", (int)+s->b, (int)(-s->b), (int)(~s->b));
}

int main(void)
{
  struct S s = {0, -1, 5, -1, 5};
  run(&s, 1);
  return 0;
}
