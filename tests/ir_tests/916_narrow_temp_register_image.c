/* An unsigned byte loaded and copied into a byte TEMP that the IR types as
 * signed: ra:known_ext proves the copy needs no `AND #255` (the load
 * zero-extended), so the TEMP's register image must pass through copies
 * unchanged.  x86_64 re-extended it by the TEMP's signedness on the way into
 * its spill slot (0x81 -> 0xffffff81) and read the slot back by type, so two
 * equal bytes compared unequal at -O1. */
#include <stdio.h>
#include <string.h>
static int bad;
__attribute__((noinline)) static void check(const unsigned char *dst, const unsigned char *src, unsigned off, unsigned size)
{
  for (unsigned i = 0; i < 48; i++)
  {
    unsigned char want = (i >= off && i < off + size) ? src[i - off] : 0x5a;
    if (dst[i] != want) { printf("byte %u is %02x, want %02x\n", i, dst[i], want); bad++; return; }
  }
}
int main(void) { unsigned char s[16], d[48]; for (int i = 0; i < 16; i++) s[i] = 0x81 + i * 7; memset(d, 0x5a, 48); memcpy(d + 8, s, 9); check(d, s, 8, 9); printf("bad %d\n", bad); return 0; }
