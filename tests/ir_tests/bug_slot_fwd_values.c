/* ssa:slot_const forwards a register stored to a frame slot: not once the
 * parameter was assigned, not past another write, not with another width. */
#include <stdio.h>

struct S
{
  unsigned a : 6, b : 11, c : 15;
};
struct P
{
  int x, y;
};
union U
{
  unsigned w;
  float f;
  unsigned char b[4];
};
struct S sA = {5, 1000, 30000};

__attribute__((noinline)) int param_assigned(int n)
{
  struct P p;
  p.x = n;
  p.y = 1;
  n = n * 3 + 1; /* p.x keeps the old n */
  return p.x * 100 + n + p.y;
}

__attribute__((noinline)) int param_loop(int n)
{
  struct P p;
  int s = 0;
  p.x = n;
  while (n > 0)
  {
    n--;
    s += p.x;
  }
  return s;
}

__attribute__((noinline)) int temp_in_loop(int n)
{
  struct P p = {0, 0};
  int s = 0;
  for (int i = 0; i < n; i++)
  {
    s = s * 10 + p.x; /* the previous trip's value */
    p.x = i * i + 1;
    s += p.x;
  }
  return s + p.x;
}

__attribute__((noinline)) int other_write(int n, int c)
{
  struct P p;
  p.x = n + 7;
  if (c)
    p.x = n * 2;
  return p.x;
}

__attribute__((noinline)) unsigned bits(unsigned x)
{
  struct S s = sA;
  s.b += x;
  s.a = s.b;
  return s.a * 1000000u + s.b * 100u + (s.c & 63);
}

__attribute__((noinline)) unsigned pun(float f, int k)
{
  union U u;
  u.f = f;
  unsigned r = u.w;
  u.w = r + 1;
  return r ^ u.b[k & 3];
}

__attribute__((noinline)) long long wide(long long v)
{
  struct
  {
    long long q;
    int t;
  } s;
  s.q = v * 3;
  s.t = (int)s.q;
  ((int *)&s.q)[1] = 1;
  return s.q + s.t;
}

int main(void)
{
  printf("%d %d %d\n", param_assigned(5), param_loop(4), temp_in_loop(4));
  printf("%d %d\n", other_write(3, 0), other_write(3, 1));
  printf("%u %u %lld\n", bits(1100), pun(1.5f, 2), wide(7));
  return 0;
}
