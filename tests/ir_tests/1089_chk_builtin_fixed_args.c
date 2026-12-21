#include <stdio.h>
#include <string.h>

/* __builtin___*_chk fixed arguments and the object-size argument must be
 * converted to the _chk parameter types (int, size_t, ...), not passed in
 * their own type: a long long fill value / length / size otherwise occupies
 * two AAPCS registers and shifts every later argument. */

__attribute__((noinline)) void do_memset_unknown(char *d, long long c, unsigned n)
{
  __builtin___memset_chk(d, c, n, (__SIZE_TYPE__)-1);
  d[n] = 0;
}

__attribute__((noinline)) void do_memset_checked(char *d, long long c, unsigned n)
{
  __builtin___memset_chk(d, c, n, 16);
  d[n] = 0;
}

__attribute__((noinline)) void do_memcpy_checked(void *d, const void *s,
                                                 long long n, long long sz)
{
  __builtin___memcpy_chk(d, s, n, sz);
}

__attribute__((noinline)) void do_strncpy_checked(char *d, const char *s,
                                                  long long n, long long sz)
{
  __builtin___strncpy_chk(d, s, n, sz);
  d[n] = 0;
}

__attribute__((noinline)) void do_strcpy_checked(char *d, const char *s, long long sz)
{
  __builtin___strcpy_chk(d, s, sz);
}

__attribute__((noinline)) void do_snprintf_checked(char *d, long long n,
                                                   long long flag, long long sz,
                                                   int a, int b)
{
  __builtin___snprintf_chk(d, n, flag, sz, "%d %d", a, b);
}

__attribute__((noinline)) void do_sprintf_checked(char *d, long long flag,
                                                  long long sz, int a, int b)
{
  __builtin___sprintf_chk(d, flag, sz, "%d %d", a, b);
}

__attribute__((noinline)) void do_plain(char *d)
{
  __builtin___memset_chk(d, 'Z', 3, sizeof(char) * 8);
  d[3] = 0;
}

int main(void)
{
  char b[16] = "...........";
  char src[] = "0123456789abcdef";
  char dst[16];

  do_memset_unknown(b, 65, 4);
  printf("memset_unknown=%s\n", b);

  memset(b, '.', 16);
  do_memset_checked(b, 66, 5);
  printf("memset_checked=%s\n", b);

  memset(dst, '?', 16);
  do_memcpy_checked(dst, src, 6, 16);
  dst[6] = 0;
  printf("memcpy=%s\n", dst);

  memset(dst, '.', 16);
  do_strncpy_checked(dst, "xyz", 6, 16);
  printf("strncpy=%s\n", dst);

  memset(dst, '.', 16);
  do_strcpy_checked(dst, "hello", 16);
  printf("strcpy=%s\n", dst);

  char fmtbuf[32];
  do_snprintf_checked(fmtbuf, 16, 0, 32, 7, 8);
  printf("snprintf=%s\n", fmtbuf);

  do_sprintf_checked(fmtbuf, 0, 32, 9, 10);
  printf("sprintf=%s\n", fmtbuf);

  char plain[8];
  do_plain(plain);
  printf("plain=%s\n", plain);

  return 0;
}
