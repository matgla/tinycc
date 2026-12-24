/* ALU immediates the ARM backend encodes through the complementary form:
 * ADD #k as SUB #-k, CMP #k as CMN #-k, ORR #k as ORN #~k, AND #k as BIC #~k,
 * and a 64-bit ADC/SBC half as SBC/ADC #~k (the constant used to come from the
 * literal pool).  Comparisons read the flags of the rewritten forms (signed and
 * unsigned, both sides of the constant), and the constants that must NOT be
 * negated (0, INT_MIN) still work. */
#include <stdio.h>
#include <limits.h>

#define N __attribute__((noinline))

N int add_m32768(int x) { return x + (int)0xffff8000; }
N int sub_m32768(int x) { return x - (-32768); }
N unsigned sub_big(unsigned x) { return x - 0xff000001u; }
N int add_intmin(int x) { return (int)((unsigned)x + 0x80000000u); }
N int lt_m32768(int x) { return x < -32768; }
N int ge_m32768(int x) { return x >= -32768; }
N int eq_m256(int x) { return x == -256; }
N int ltu_big(unsigned x) { return x < 0xffffff00u; }
N int geu_big(unsigned x) { return x >= 0xffffff00u; }
N int gt_m65536(int x) { return x > -65536; }
N unsigned orr_inv(unsigned x) { return x | 0xffff00ffu; }
N unsigned and_inv(unsigned x) { return x & 0xff00ffffu; }
N unsigned xor_inv(unsigned x) { return x ^ 0xffff7fffu; }
N long long add64(long long x) { return x + 0xffffff00ffff8000LL; }
N long long sub64(long long x) { return x - (long long)0xffff8000ffff8000ULL; }
N unsigned long long sub64u(unsigned long long x) { return x - 0x00000000ff000001ULL; }
N int sat(int x) { /* gsm-style saturation */
  if ((unsigned)(x - (-32768)) > 0xffff)
    x = x < 0 ? -32768 : 32767;
  return x;
}
N int count_below(const int *a, int n) { /* in a loop: flags of CMN reused per trip */
  int c = 0;
  for (int i = 0; i < n; i++)
    if (a[i] < -32768)
      c++;
  return c;
}

int main(void)
{
  static const int xs[] = {0, 1, -1, 32767, 32768, -32767, -32768, -32769, -65535, -65536, -65537,
                           -256, -255, -257, INT_MAX, INT_MIN, INT_MIN + 1, 0x7fff8000, 123456789};
  unsigned h = 0;
  for (unsigned i = 0; i < sizeof xs / sizeof xs[0]; i++) {
    int x = xs[i];
    unsigned u = (unsigned)x;
    printf("%d: %d %d %u %d | %d %d %d %d %d %d | %08x %08x %08x | %d\n", x, add_m32768(x), sub_m32768(x),
           sub_big(u), add_intmin(x), lt_m32768(x), ge_m32768(x), eq_m256(x), ltu_big(u), geu_big(u),
           gt_m65536(x), orr_inv(u), and_inv(u), xor_inv(u), sat(x));
    long long y = ((long long)x << 20) ^ x;
    printf("  %lld %lld %llu\n", add64(y), sub64(y), sub64u((unsigned long long)y));
    h = h * 31 + (unsigned)count_below(xs + i, (int)(sizeof xs / sizeof xs[0]) - (int)i);
  }
  printf("%u\n", h);
  return 0;
}
