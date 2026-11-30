/* @bswap at run time (test_at_bswap.py checks the code): every byte distinct
   and top bits set, so a byte in the wrong place, unswapped words or a lost
   sign shows; noinline keeps the operands out of constant folding. */
#include <stdint.h>
#include <stdio.h>

static uint16_t __attribute__((noinline)) s16(uint16_t x) { return @bswap(x); }
static int16_t __attribute__((noinline)) si16(int16_t x) { return @bswap(x); }
static uint32_t __attribute__((noinline)) s32(uint32_t x) { return @bswap(x); }
static int32_t __attribute__((noinline)) si32(int32_t x) { return @bswap(x); }
static uint64_t __attribute__((noinline)) s64(uint64_t x) { return @bswap(x); }
static uint8_t __attribute__((noinline)) s8(uint8_t x) { return @bswap(x); }
static uint32_t __attribute__((noinline)) once(const uint32_t **pp) { return @bswap(*(*pp)++); }

int main(void)
{
  int errors = 0;
#define CHECK(e)                                                                                                       \
  if (!(e))                                                                                                            \
    errors++, printf("FAIL line %d: %s\n", __LINE__, #e);
  CHECK(s16(0x1234) == 0x3412);
  CHECK(s16(0xff00) == 0x00ff);
  CHECK(si16(0x0080) == (int16_t)0x8000);
  CHECK(si16((int16_t)0x80ff) == (int16_t)0xff80);
  CHECK(s32(0x12345678u) == 0x78563412u);
  CHECK(s32(0x000000ffu) == 0xff000000u);
  CHECK(si32(0x80) == (int32_t)0x80000000);
  CHECK(s64(0x0102030405060708ull) == 0x0807060504030201ull);
  CHECK(s64(0x8899aabbccddeeffull) == 0xffeeddccbbaa9988ull);
  CHECK(s64(0x00000000ffffffffull) == 0xffffffff00000000ull);
  CHECK(s64(s64(0x0123456789abcdefull)) == 0x0123456789abcdefull);
  CHECK(s8(0xa5) == 0xa5);
  const uint32_t pair[2] = {0x01000000u, 5};
  const uint32_t *p = pair;
  CHECK(once(&p) == 1 && p == pair + 1); /* the operand is evaluated once */
  printf(errors ? "FAIL\n" : "OK\n");
  return errors;
}
