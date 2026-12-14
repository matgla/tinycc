/* ssa:addr_reassoc: indexed accesses at `x + c`, `x - c` and `c - x` off one
 * base share `B = base +/- (x << s)` and read [B, #(c << s)] (gsm's long-term
 * predictor, `wt[k] * dp[k - lambda]` for 40 constant k).  Checks every index
 * form and scale, loads and stores interleaved through one base, negative and
 * large offsets (out of the immediate range: left alone), a redefined index
 * variable, and an aliasing store between two members. */
#include <stdio.h>
#include <limits.h>

#define N __attribute__((noinline))

short dpbuf[300];
static short *const dpmid = dpbuf + 150;

/* gsm's correlation: dp[k - lambda] for k = 0..7, lambda the loop variable. */
N int ltp(const short *wt, const short *dp, int lo, int hi)
{
  int best = INT_MIN, bl = -1;
  for (int lambda = lo; lambda <= hi; lambda++) {
    int r = wt[0] * dp[0 - lambda] + wt[1] * dp[1 - lambda] + wt[2] * dp[2 - lambda] + wt[3] * dp[3 - lambda] +
            wt[4] * dp[4 - lambda] + wt[5] * dp[5 - lambda] + wt[6] * dp[6 - lambda] + wt[7] * dp[7 - lambda];
    if (r > best) { best = r; bl = lambda; }
  }
  return best ^ bl;
}

N unsigned bytes(const unsigned char *b, int x)
{
  return b[x + 1] + (b[x + 2] << 8) + (b[x - 1] << 16) + ((unsigned)b[x + 7] << 24);
}

N int words(int *w, int x)
{
  w[x + 2] = w[x + 1] + w[x + 3];   /* stores and loads share the base */
  w[x + 4] = w[x + 2] * 3;
  return w[x + 2] - w[x + 4] + w[x];
}

N int far_offsets(const int *w, int x)
{
  return w[x + 1] + w[x + 2000] + w[x - 100] + w[x + 3];   /* +8000 and -400 bytes do not fit */
}

N int aliased(short *a, short *b, int x)
{
  int s = a[x + 1];
  b[0] = 99;                       /* may be a[x + 2] */
  s += a[x + 2] * 2;
  return s + a[x + 3];
}

N int redefined(const short *p, int x, int n)
{
  int s = 0;
  for (int i = 0; i < n; i++) {
    s += p[x + 1] - p[x + 2];
    x += 3;
    s += p[x - 1] * p[x - 2];
  }
  return s;
}

N unsigned uidx(const unsigned short *p, unsigned u)
{
  return p[u + 1] + p[u + 2] + p[u - 1];
}

/* Unsigned index arithmetic wraps: p[u + 1] with u = UINT_MAX is p[0].
 * On LP64 the index is zero-extended after the add, so the sum cannot be
 * split there; a signed int made from an unsigned sum neither. */
N int wrapidx(const short *p, unsigned u)
{
  return p[u + 1] * 3 + p[u + 2] + p[(int)(u + 3u)] * 5 + p[(int)(u + 4u)];
}

int main(void)
{
  short wt[8];
  for (int i = 0; i < 300; i++)
    dpbuf[i] = (short)((i * 7919) % 65536 - 32768);
  for (int i = 0; i < 8; i++)
    wt[i] = (short)(i & 1 ? -1000 * i : 1234 * i - 32768);
  printf("ltp %d %d\n", ltp(wt, dpmid, 40, 120), ltp(wt, dpmid, -100, -40));

  unsigned char b[64];
  for (int i = 0; i < 64; i++)
    b[i] = (unsigned char)(i * 37 + 11);
  printf("bytes %u %u\n", bytes(b, 1), bytes(b + 20, 30));

  int w[64];
  for (int i = 0; i < 64; i++)
    w[i] = i * i - 300;
  int w1 = words(w, 0);
  int w2 = words(w + 30, -5);
  printf("words %d %d\n", w1, w2);

  static int big[4200];
  for (int i = 0; i < 4200; i++)
    big[i] = i ^ 0x5555;
  printf("far %d\n", far_offsets(big + 150, 7));

  short a[16];
  for (int i = 0; i < 16; i++)
    a[i] = (short)(i * 1000 - 8000);
  int al1 = aliased(a, a + 5, 3);
  int al2 = aliased(a, a + 9, 3);
  printf("alias %d %d\n", al1, al2);
  printf("redef %d\n", redefined(dpbuf, 10, 30));
  unsigned short us[8] = {1, 65535, 3, 40000, 5, 6, 7, 8};
  printf("uidx %u %u\n", uidx(us, 1), uidx(us + 4, 1));
  printf("wrap %d %d\n", wrapidx(dpbuf + 10, 0xffffffffu), wrapidx(dpbuf + 10, 4));
  return 0;
}
