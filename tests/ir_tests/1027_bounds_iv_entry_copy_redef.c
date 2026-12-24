#include <stdio.h>

__attribute__((noinline)) static unsigned f_postinc_entry(unsigned i, unsigned n)
{
  unsigned hits = 0;
  if (i++ < n)
  {
    do
    {
      if (i < n)
        hits++;
      else
        hits += 100;
      i++;
    } while (i < n);
  }
  return hits;
}

__attribute__((noinline)) static unsigned f_bounds_check(unsigned i, unsigned n, unsigned *arr)
{
  unsigned sum = 0;
  if (i++ < n)
  {
    do
    {
      if (i < n)
        sum += arr[i];
      else
        sum += 1000;
      i++;
    } while (i < n);
  }
  return sum;
}

int main(void)
{
  unsigned arr[4] = {10, 20, 30, 40};
  printf("%u\n", f_postinc_entry(0, 1));
  printf("%u\n", f_postinc_entry(0, 3));
  printf("%u\n", f_bounds_check(0, 1, arr));
  printf("%u\n", f_bounds_check(0, 3, arr));
  return 0;
}
