/* memmove / memcmp / bcopy / mempcpy as the string builtins bind them
 * (__tcc_* in libtcc1; on x86_64 SSE2, 16 bytes at a time in the direction
 * the overlap allows): every length up to 69, every overlap distance either
 * way, memcmp's first difference at each position, against byte loops. */
#include <stdio.h>
#include <string.h>
#include <strings.h>

/* GNU, declared here: _GNU_SOURCE would also bring newlib's basename, whose
   asm label needs __GNUC__, which tcc defines only for some targets */
void *mempcpy(void *dst, const void *src, size_t n);

static unsigned char buf[256], ref[256];

static void fill(void)
{
  for (int i = 0; i < 256; i++)
    buf[i] = ref[i] = (unsigned char)(i * 37 + 11);
}

static void ref_move(unsigned char *d, const unsigned char *s, int n)
{
  unsigned char t[256];
  for (int i = 0; i < n; i++)
    t[i] = s[i];
  for (int i = 0; i < n; i++)
    d[i] = t[i];
}

int main(void)
{
  int bad = 0;
  unsigned h = 0;
  for (int n = 0; n < 70; n++)
    for (int d = -40; d <= 40; d++)
    {
      const int so = 80, dof = 80 + d;
      fill();
      void *r = memmove(buf + dof, buf + so, n);
      ref_move(ref + dof, ref + so, n);
      if (r != buf + dof || memcmp(buf, ref, 256) != 0)
        bad++;
      fill();
      bcopy(buf + so, buf + dof, n);
      ref_move(ref + dof, ref + so, n);
      for (int i = 0; i < 256; i++)
        bad += buf[i] != ref[i];
    }
  fill();
  if (mempcpy(buf, buf + 100, 33) != buf + 33 || buf[32] != ref[132])
    bad++;
  for (int n = 0; n < 40; n++)
    for (int p = 0; p <= n; p++)
    {
      unsigned char a[64], b[64];
      for (int i = 0; i < 64; i++)
        a[i] = b[i] = (unsigned char)(i * 7);
      if (p < n)
        b[p] = (unsigned char)(a[p] + (p & 1 ? 1 : -1)); /* both signs */
      const int r = memcmp(a, b, n);
      const int want = p < n ? (int)a[p] - (int)b[p] : 0;
      if ((r < 0) != (want < 0) || (r > 0) != (want > 0))
        bad++;
      h = h * 3 + (r > 0) - (r < 0);
    }
  /* 0x80 against 0x7f: unsigned order */
  const unsigned char x[] = {1, 0x80}, y[] = {1, 0x7f};
  printf("unsigned: %d\n", memcmp(x, y, 2) > 0);
  printf("bad %d sig %u\n", bad, h);
  return 0;
}
