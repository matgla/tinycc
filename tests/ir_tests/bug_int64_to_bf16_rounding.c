/* long long / unsigned long long -> __bf16 rounds once, not twice via double
 * (docs/bugs/int64-to-bf16-rounds-twice.md). */
#include <limits.h>
#include <stdio.h>

__attribute__((noinline)) float rt_s(long long v) { return (float)(__bf16)v; }
__attribute__((noinline)) float rt_u(unsigned long long v) { return (float)(__bf16)v; }

int main(void)
{
  const long long s1 = (1LL << 62) + (1LL << 54) + 1; /* just above tie -> 2^62 + 2^55 */
  const unsigned long long u1 = (1ULL << 63) + (1ULL << 55) + 1; /* just above tie -> 2^63 + 2^56 */
  const long long s_tie_even = (1LL << 62) + (1LL << 54); /* exact tie, kept even -> 2^62 */
  const long long s_tie_odd = (1LL << 62) + (1LL << 55) + (1LL << 54); /* exact tie, kept odd -> 2^62 + 2^56 */

  printf("%.1f %.1f\n", (double)(float)(__bf16)s1, (double)rt_s(s1));
  printf("%.1f %.1f\n", (double)(float)(__bf16)u1, (double)rt_u(u1));
  printf("%.1f %.1f\n", (double)(float)(__bf16)s_tie_even, (double)rt_s(s_tie_even));
  printf("%.1f %.1f\n", (double)(float)(__bf16)s_tie_odd, (double)rt_s(s_tie_odd));
  printf("%.1f %.1f\n", (double)(float)(__bf16)LLONG_MIN, (double)rt_s(LLONG_MIN));
  printf("%.1f %.1f\n", (double)(float)(__bf16)ULLONG_MAX, (double)rt_u(ULLONG_MAX));
  printf("%.1f %.1f\n", (double)(float)(__bf16)0LL, (double)rt_s(0LL));
  printf("%.1f %.1f\n", (double)(float)(__bf16)(-1LL), (double)rt_s(-1LL));
  return 0;
}
