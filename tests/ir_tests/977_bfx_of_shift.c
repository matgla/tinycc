/* ssa:narrow: a field extract of a shifted value reads the field from the
 * unshifted one, UBFX/SBFX(x SHR/SAR #n, #lsb, #w) -> (x, #(lsb+n), #w) while
 * lsb+n+w <= 32 (gsm's `(word)(prod >> 15)` is one sbfx #15, #16).  Checks
 * signed/unsigned sources and results, widths 1/8/16, fields that end at bit
 * 31 and ones that would run past it (left alone), a shift with another use,
 * and narrow parameters extended straight into their register. */
#include <stdio.h>
#include <limits.h>

#define N __attribute__((noinline))

N int s16_sar15(int x) { return (short)(x >> 15); }
N int s16_shr15(unsigned x) { return (short)(x >> 15); }
N int s16_sar16(int x) { return (short)(x >> 16); }
N int s16_sar17(int x) { return (short)(x >> 17); }   /* 17 + 16 > 32: stays */
N unsigned u16_sar7(int x) { return (unsigned short)(x >> 7); }
N unsigned u16_sar20(int x) { return (unsigned short)(x >> 20); }   /* past bit 31 */
N int s8_shr3(unsigned x) { return (signed char)(x >> 3); }
N unsigned u8_shr24(unsigned x) { return (unsigned char)(x >> 24); }
N int s8_sar24(int x) { return (signed char)(x >> 24); }
N unsigned bit_sar31(int x) { return (x >> 31) & 1; }
N int field_mid(unsigned x) { return (signed char)((x >> 4) >> 6); }
/* The shift is read twice: only the extract may not take it over. */
N int shared(int x, int *out) { int t = x >> 9; *out = t; return (short)t; }
N int mult_r(short a, short b) { return (short)(((int)a * b + 16384) >> 15); }
N int params(signed char a, unsigned char b, short c, unsigned short d) { return a * 3 + b * 5 + c * 7 + d * 11; }

static const unsigned v[] = {0, 1, 0x7fff, 0x8000, 0xffff, 0x10000, 0x12345678, 0x7fffffff,
                             0x80000000u, 0x80000001u, 0xdeadbeefu, 0xfffe0001u, 0xffff8000u, 0xffffffffu};

int main(void)
{
  unsigned h = 0;
  for (unsigned k = 0; k < sizeof v / sizeof v[0]; k++) {
    unsigned u = v[k];
    int s = (int)u, o = 0;
    int r[] = {s16_sar15(s), s16_shr15(u), s16_sar16(s), s16_sar17(s), (int)u16_sar7(s), (int)u16_sar20(s),
               s8_shr3(u), (int)u8_shr24(u), s8_sar24(s), (int)bit_sar31(s), field_mid(u), shared(s, &o), o};
    printf("%08x:", u);
    for (unsigned j = 0; j < sizeof r / sizeof r[0]; j++) {
      printf(" %d", r[j]);
      h = h * 33 + (unsigned)r[j];
    }
    printf("\n");
  }
  int m = 0;
  for (int a = -32768; a <= 32767; a += 4093)
    for (int b = -32768; b <= 32767; b += 3001)
      m = m * 5 + mult_r((short)a, (short)b);
  printf("mult %d %d %d\n", m, mult_r(-32768, -32768), mult_r(32767, -32768));
  printf("params %d %d\n", params(-128, 255, -32768, 65535), params(127, 0, 32767, 0));
  printf("hash %u\n", h);
  return 0;
}
