/* Plain C (no yasc) calling a yasc function returning !int: an unsigned long
 * long, the value in the low word, the error in the high word (0 = none) --
 * on LP64 the top 16 bits, which leaves 48 for a pointer payload. */
#include <stdio.h>

#if __SIZEOF_POINTER__ == 8
#define EU_ERR_SHIFT 48
#else
#define EU_ERR_SHIFT 32
#endif

extern unsigned long long yasc_parse(const char *s);

void abi_check(void)
{
  unsigned long long r = yasc_parse("42");
  printf("abi ok %u err %u\n", (unsigned)r, (unsigned)(r >> EU_ERR_SHIFT));
  r = yasc_parse("4x");
  printf("abi err %u\n", (unsigned)(r >> EU_ERR_SHIFT));
}
