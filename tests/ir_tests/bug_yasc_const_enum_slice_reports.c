/* yasc constexpr, cast<enum>, error unions and slices: the third batch */
#pragma yasc
#include <stdio.h>
#include <stdint.h>

constexpr _Bool T = 1;
constexpr int M = (int)0x80000000u;
constexpr int e = 2;
constexpr int X = e+1;
/* was: A = 5; */ constexpr int A = 6;
constexpr int B = 7 /* 3 */;
constexpr if (0) { constexpr int C = 1; } else { constexpr int C = 2; }

enum E { E1 = 10, E2 = -1, E3 = 0x7fffffffffffffffLL };
__attribute__((noinline)) static long long enum_span(long long v) { return cast<enum(enum E)>(v); }

__attribute__((noinline)) static int assign(int v)
{
  !int r = 1;
  r = v;
  int k = 0;
  for (int i = 0; i < 2; r = v + i, i++)
    k++;
  return (r catch 0) + k;
}

static const []const char s_static = "a\0b";

__attribute__((noinline)) static unsigned str_len(void)
{
  []const char s_local = "a\0b";
  return s_local.len * 10 + s_static.len;
}

__attribute__((noinline)) static int at([]const int s, long long i) { return s[i]; }

int main(void)
{
  @discard(printf("%d\n", T));
  @discard(printf("%d %d %d\n", (int)sizeof(M), M < 0u ? 0 : 1, X * 2));
  @discard(printf("%d %d %d\n", A, B, C));
  @discard(printf("%lld %lld\n", enum_span(10), enum_span(0x7fffffffffffffffLL)));
  @discard(printf("%d\n", assign(9)));
  @discard(printf("%u\n", str_len()));
  static int a[4] = { 1, 2, 3, 4 };
  @discard(printf("%d\n", at(a, 3)));
  @discard(printf("%d\n", at(a, 4294967298LL)));
  return 0;
}
