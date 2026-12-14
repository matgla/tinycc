/* Signed division and remainder by +-2^n without a divide (sdiv_pow2):
 * C truncates toward zero and the remainder takes the dividend's sign; int
 * and long long, every edge dividend (0, +-1, the type's minimum and
 * maximum) and divisors up to 2^30 / 2^62, negative ones too. */
#include <stdio.h>
#include <limits.h>

static const int v32[] = {0, 1, -1, 2, -2, 3, -3, 7, -7, 8, -8, 9, -9, 1023, -1023, 1024, -1025,
                          123456789, -123456789, INT_MAX, INT_MIN, INT_MIN + 1, INT_MAX - 1, 1 << 30, -(1 << 30)};
static const long long v64[] = {0, 1, -1, 7, -7, 15, -15, 16, -17, 4294967295LL, -4294967296LL, 4294967297LL,
                                0x123456789abcdefLL, -0x123456789abcdefLL, LLONG_MAX, LLONG_MIN, LLONG_MIN + 1,
                                1LL << 62, -(1LL << 62), (1LL << 40) + 5, -(1LL << 40) - 5};
__attribute__((noinline)) int d32_p2(int x) { return x / 2; }
__attribute__((noinline)) int r32_p2(int x) { return x % 2; }
__attribute__((noinline)) int d32_p4(int x) { return x / 4; }
__attribute__((noinline)) int r32_p4(int x) { return x % 4; }
__attribute__((noinline)) int d32_p8(int x) { return x / 8; }
__attribute__((noinline)) int r32_p8(int x) { return x % 8; }
__attribute__((noinline)) int d32_p16(int x) { return x / 16; }
__attribute__((noinline)) int r32_p16(int x) { return x % 16; }
__attribute__((noinline)) int d32_p1024(int x) { return x / 1024; }
__attribute__((noinline)) int r32_p1024(int x) { return x % 1024; }
__attribute__((noinline)) int d32_p1048576(int x) { return x / 1048576; }
__attribute__((noinline)) int r32_p1048576(int x) { return x % 1048576; }
__attribute__((noinline)) int d32_p536870912(int x) { return x / 536870912; }
__attribute__((noinline)) int r32_p536870912(int x) { return x % 536870912; }
__attribute__((noinline)) int d32_p1073741824(int x) { return x / 1073741824; }
__attribute__((noinline)) int r32_p1073741824(int x) { return x % 1073741824; }
__attribute__((noinline)) int d32_m2(int x) { return x / -2; }
__attribute__((noinline)) int r32_m2(int x) { return x % -2; }
__attribute__((noinline)) int d32_m4(int x) { return x / -4; }
__attribute__((noinline)) int r32_m4(int x) { return x % -4; }
__attribute__((noinline)) int d32_m8(int x) { return x / -8; }
__attribute__((noinline)) int r32_m8(int x) { return x % -8; }
__attribute__((noinline)) int d32_m1024(int x) { return x / -1024; }
__attribute__((noinline)) int r32_m1024(int x) { return x % -1024; }
__attribute__((noinline)) int d32_m1073741824(int x) { return x / -1073741824; }
__attribute__((noinline)) int r32_m1073741824(int x) { return x % -1073741824; }
__attribute__((noinline)) long long d64_p2(long long x) { return x / (2LL); }
__attribute__((noinline)) long long r64_p2(long long x) { return x % (2LL); }
__attribute__((noinline)) long long d64_p4(long long x) { return x / (4LL); }
__attribute__((noinline)) long long r64_p4(long long x) { return x % (4LL); }
__attribute__((noinline)) long long d64_p16(long long x) { return x / (16LL); }
__attribute__((noinline)) long long r64_p16(long long x) { return x % (16LL); }
__attribute__((noinline)) long long d64_p1048576(long long x) { return x / (1048576LL); }
__attribute__((noinline)) long long r64_p1048576(long long x) { return x % (1048576LL); }
__attribute__((noinline)) long long d64_p2147483648(long long x) { return x / (2147483648LL); }
__attribute__((noinline)) long long r64_p2147483648(long long x) { return x % (2147483648LL); }
__attribute__((noinline)) long long d64_p4294967296(long long x) { return x / (4294967296LL); }
__attribute__((noinline)) long long r64_p4294967296(long long x) { return x % (4294967296LL); }
__attribute__((noinline)) long long d64_p1099511627776(long long x) { return x / (1099511627776LL); }
__attribute__((noinline)) long long r64_p1099511627776(long long x) { return x % (1099511627776LL); }
__attribute__((noinline)) long long d64_p2305843009213693952(long long x) { return x / (2305843009213693952LL); }
__attribute__((noinline)) long long r64_p2305843009213693952(long long x) { return x % (2305843009213693952LL); }
__attribute__((noinline)) long long d64_p4611686018427387904(long long x) { return x / (4611686018427387904LL); }
__attribute__((noinline)) long long r64_p4611686018427387904(long long x) { return x % (4611686018427387904LL); }
__attribute__((noinline)) long long d64_m2(long long x) { return x / (-2LL); }
__attribute__((noinline)) long long r64_m2(long long x) { return x % (-2LL); }
__attribute__((noinline)) long long d64_m16(long long x) { return x / (-16LL); }
__attribute__((noinline)) long long r64_m16(long long x) { return x % (-16LL); }
__attribute__((noinline)) long long d64_m8589934592(long long x) { return x / (-8589934592LL); }
__attribute__((noinline)) long long r64_m8589934592(long long x) { return x % (-8589934592LL); }
__attribute__((noinline)) long long d64_m4611686018427387904(long long x) { return x / (-4611686018427387904LL); }
__attribute__((noinline)) long long r64_m4611686018427387904(long long x) { return x % (-4611686018427387904LL); }

static unsigned long long h = 1469598103934665603ULL;
static void mix(unsigned long long v) { h = (h ^ v) * 1099511628211ULL; }

int main(void)
{
  for (unsigned k = 0; k < sizeof v32 / sizeof v32[0]; k++)
  {
    const int x = v32[k];
    mix((unsigned)d32_p2(x)); mix((unsigned)r32_p2(x));
    mix((unsigned)d32_p4(x)); mix((unsigned)r32_p4(x));
    mix((unsigned)d32_p8(x)); mix((unsigned)r32_p8(x));
    mix((unsigned)d32_p16(x)); mix((unsigned)r32_p16(x));
    mix((unsigned)d32_p1024(x)); mix((unsigned)r32_p1024(x));
    mix((unsigned)d32_p1048576(x)); mix((unsigned)r32_p1048576(x));
    mix((unsigned)d32_p536870912(x)); mix((unsigned)r32_p536870912(x));
    mix((unsigned)d32_p1073741824(x)); mix((unsigned)r32_p1073741824(x));
    mix((unsigned)d32_m2(x)); mix((unsigned)r32_m2(x));
    mix((unsigned)d32_m4(x)); mix((unsigned)r32_m4(x));
    mix((unsigned)d32_m8(x)); mix((unsigned)r32_m8(x));
    mix((unsigned)d32_m1024(x)); mix((unsigned)r32_m1024(x));
    mix((unsigned)d32_m1073741824(x)); mix((unsigned)r32_m1073741824(x));
    printf("%d: %llx\n", x, h);
  }
  for (unsigned k = 0; k < sizeof v64 / sizeof v64[0]; k++)
  {
    const long long x = v64[k];
    mix((unsigned long long)d64_p2(x)); mix((unsigned long long)r64_p2(x));
    mix((unsigned long long)d64_p4(x)); mix((unsigned long long)r64_p4(x));
    mix((unsigned long long)d64_p16(x)); mix((unsigned long long)r64_p16(x));
    mix((unsigned long long)d64_p1048576(x)); mix((unsigned long long)r64_p1048576(x));
    mix((unsigned long long)d64_p2147483648(x)); mix((unsigned long long)r64_p2147483648(x));
    mix((unsigned long long)d64_p4294967296(x)); mix((unsigned long long)r64_p4294967296(x));
    mix((unsigned long long)d64_p1099511627776(x)); mix((unsigned long long)r64_p1099511627776(x));
    mix((unsigned long long)d64_p2305843009213693952(x)); mix((unsigned long long)r64_p2305843009213693952(x));
    mix((unsigned long long)d64_p4611686018427387904(x)); mix((unsigned long long)r64_p4611686018427387904(x));
    mix((unsigned long long)d64_m2(x)); mix((unsigned long long)r64_m2(x));
    mix((unsigned long long)d64_m16(x)); mix((unsigned long long)r64_m16(x));
    mix((unsigned long long)d64_m8589934592(x)); mix((unsigned long long)r64_m8589934592(x));
    mix((unsigned long long)d64_m4611686018427387904(x)); mix((unsigned long long)r64_m4611686018427387904(x));
    printf("%lld: %llx\n", x, h);
  }
  /* in a loop, with the dividend computed */
  long long acc = 0;
  for (int i = -50; i < 50; i++)
    acc += (i * 7) % 4 + (i * 13) / 8 + (long long)i * 1000000007LL % 32 + ((long long)i << 35) / 1024;
  printf("loop: %lld\n", acc);
  return 0;
}
