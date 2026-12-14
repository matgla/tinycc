/* Shapes where ssa:vrp must NOT assume a range: negative dividends, unsigned
 * wrap-around, unsigned compares feeding signed differences, a variable the
 * loop changes in both directions, an address-taken counter written through a
 * pointer, a volatile, a step of unknown sign, negative LP64 indices and an
 * int -> long long of negative values. */
#include <stdio.h>

int data[64];

__attribute__((noinline)) int neg_div(int lo, int hi)
{
  int s = 0;
  for (int i = lo; i < hi; i++)
    s += i / 2 * 7 + i % 4 + (i >> 1);
  return s;
}

__attribute__((noinline)) unsigned umid(unsigned l, unsigned r)
{
  unsigned acc = 0;
  while (l <= r)
  {
    unsigned mid = l + (r - l) / 2;
    acc = acc * 31 + mid;
    if (r - l < 3)
      break;
    l = mid + 1;
  }
  return acc;
}

__attribute__((noinline)) int unsigned_rel(int a, int b)
{
  if ((unsigned)a <= (unsigned)b)
    return (b - a) / 2 + (b - a) % 4;
  return 99;
}

__attribute__((noinline)) int wobble(int n)
{
  int x = 5, s = 0;
  for (int i = 0; i < n; i++)
  {
    s += x / 2 + x % 4;
    x = (i & 1) ? x - 9 : x + 4;
  }
  return s;
}

__attribute__((noinline)) int addr_taken(int n)
{
  int i = 0, s = 0;
  int *p = &i;
  while (i < n)
  {
    s += i / 2 + i % 4;
    *p -= 3;
    if (i < -20)
      break;
    i += 2;
  }
  return s + i;
}

volatile int vol;

__attribute__((noinline)) int volatile_reads(void)
{
  int s = 0;
  vol = 6;
  if (vol >= 0)
  {
    vol = -5;
    s = vol / 2 + vol % 4;
  }
  return s;
}

__attribute__((noinline)) int any_step(int start, int step, int n)
{
  int s = 0, k = 0;
  for (int i = start; k < n; i += step, k++)
    s += i / 2 + i % 8;
  return s;
}

__attribute__((noinline)) int neg_index(int n)
{
  int *p = data + 32, s = 0;
  for (int i = -n; i < n; i++)
    s += p[i] + p[i / 2];
  return s;
}

__attribute__((noinline)) long long widen_neg(int lo, int hi)
{
  long long s = 0;
  for (int i = lo; i < hi; i++)
    s += (long long)i * 1000003 + (long long)(i / 2);
  return s;
}

__attribute__((noinline)) int equal_not_less(int a, int b)
{
  int r = 0;
  if (a <= b)
  {
    if (a < b) r += 1;
    if (a == b) r += 2;
    r += (b - a) / 2;
  }
  return r;
}

__attribute__((noinline)) int sub_wrong_way(int a, int b)
{
  if (a <= b)
    return (a - b) / 2 + (a - b) % 4;
  return 0;
}

int main(void)
{
  for (int i = 0; i < 64; i++)
    data[i] = i * 3 - 50;
  printf("neg %d %d %d\n", neg_div(-9, 9), neg_div(-100, -50), neg_div(5, 5));
  printf("umid %u %u %u\n", umid(0, 40), umid(0xfffffff0u, 0xffffffffu), umid(7, 3));
  printf("urel %d %d %d\n", unsigned_rel(5, -3), unsigned_rel(-3, 5), unsigned_rel(-9, -1));
  printf("wobble %d %d\n", wobble(10), wobble(33));
  printf("addr %d %d\n", addr_taken(10), addr_taken(-4));
  printf("vol %d\n", volatile_reads());
  printf("step %d %d %d\n", any_step(0, 3, 10), any_step(0, -3, 10), any_step(11, -7, 6));
  printf("negidx %d %d\n", neg_index(10), neg_index(31));
  printf("widen %lld %lld\n", widen_neg(-5, 5), widen_neg(-1000, -990));
  printf("eq %d %d %d\n", equal_not_less(3, 3), equal_not_less(3, 8), equal_not_less(8, 3));
  printf("subw %d %d\n", sub_wrong_way(1, 8), sub_wrong_way(-5, -5));
  return 0;
}
