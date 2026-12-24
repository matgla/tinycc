#include <stdio.h>

typedef _Complex long long cll;

int main(void)
{
  cll product = 3LL * 2i;
  cll shifted = 11 + (3LL << 34) * 1i;
  cll sum = 5LL + 2i;
  cll grouped = 4LL * (2 + 3i);

  printf("%lld %lld\n", __real__ product, __imag__ product);
  printf("%lld %lld\n", __real__ shifted, __imag__ shifted);
  printf("%lld %lld\n", __real__ sum, __imag__ sum);
  printf("%lld %lld\n", __real__ grouped, __imag__ grouped);
  return 0;
}
