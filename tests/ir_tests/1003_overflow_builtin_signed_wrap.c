/* Regression test for docs/bugs/add-overflow-builtin-emits-nonwrapping-signed-add.md:
 * __builtin_add_overflow/__builtin_sub_overflow emitted the (defined-to-wrap)
 * arithmetic as a signed ADD/SUB, so optimizers assumed it cannot overflow and
 * folded comparisons of the wrapped result against the operand wrong:
 * o_add(INT_MAX) printed 1 at -O1/-O2/-Os instead of 0. */
#include <stdio.h>
#include <limits.h>

#define LLONG_MAX_VAL 9223372036854775807LL
#define LLONG_MIN_VAL (-9223372036854775807LL - 1)

__attribute__((noinline)) int o_add(int a)
{
  int r;
  __builtin_add_overflow(a, 1, &r);
  return r > a;
}

__attribute__((noinline)) int o_sub(int a)
{
  int r;
  __builtin_sub_overflow(a, 1, &r);
  return r < a;
}

__attribute__((noinline)) int u_add(unsigned a)
{
  unsigned r;
  __builtin_add_overflow(a, 1u, &r);
  return r > a;
}

__attribute__((noinline)) int o_add64(long long a)
{
  long long r;
  __builtin_add_overflow(a, 1, &r);
  return r > a;
}

__attribute__((noinline)) int flag_add(int a)
{
  int r;
  return __builtin_add_overflow(a, 1, &r);
}

int main(void)
{
  /* The report's reproducer: the wrapped sum INT_MIN is not > INT_MAX. */
  printf("%d\n", o_add(INT_MAX)); /* 0 */
  /* No overflow: 6 > 5. */
  printf("%d\n", o_add(5));       /* 1 */
  /* Same pattern for sub: the wrapped INT_MAX is not < INT_MIN. */
  printf("%d\n", o_sub(INT_MIN)); /* 0 */
  printf("%d\n", o_sub(0));       /* 1 */
  /* Unsigned add is unaffected: 0 is not > UINT_MAX, 6 > 5. */
  printf("%d\n", u_add(UINT_MAX)); /* 0 */
  printf("%d\n", u_add(5u));       /* 1 */
  /* 64-bit result: the wrapped LLONG_MIN is not > LLONG_MAX. */
  printf("%d\n", o_add64(LLONG_MAX_VAL)); /* 0 */
  printf("%d\n", o_add64(LLONG_MIN_VAL)); /* 1 */
  /* The overflow flag itself still reports the wrap. */
  printf("%d\n", flag_add(INT_MAX)); /* 1 */
  printf("%d\n", flag_add(5));       /* 0 */
  return 0;
}