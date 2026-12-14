/* A size_t length bounded by every assignment the frontend saw keeps a
 * fortified copy into a big-enough object a plain memcpy: no runtime check.
 * size_t is 64-bit on LP64, where the bound was only recorded for 32-bit
 * stores (builtins/memmove-chk: `l` is at most 4 after the loop). */
#include <stdio.h>
#include <string.h>

static int chk_calls;
void *__memcpy_chk(void *d, const void *s, size_t n, size_t os)
{
  chk_calls++;
  if (n > os)
    return 0;
  return memcpy(d, s, n);
}

volatile size_t l1 = 1;
const char src[] = "abcdefgh";

int main(void)
{
  char buf[20];
  size_t l = 4;
  unsigned long long w = 2;
  memset(buf, '.', sizeof buf);
  for (int i = 0; i < 4; ++i)
  {
    if (i == (int)l1 - 1)
      l = 2, w = 1;
    else if (i == (int)l1)
      l = 3, w = 3;
    else if (i == (int)l1 + 1)
      l = 4, w = 4;
  }
  __builtin___memcpy_chk(&buf[16], src, l, __builtin_object_size(&buf[16], 0));
  __builtin___memcpy_chk(&buf[12], src + 2, w, __builtin_object_size(&buf[12], 0));
  printf("%d %.20s\n", chk_calls, buf);
  /* An unknown length still checks at run time. */
  __builtin___memcpy_chk(&buf[18], src, l1, __builtin_object_size(&buf[18], 0));
  printf("%d %.20s\n", chk_calls, buf);
  return 0;
}
