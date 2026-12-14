/* 16x16 -> 32 signed multiplies of sign-extended halfwords become SMUL<x><y>
 * (with an addend, SMLA<x><y>) at -O1 and up, the SXTH / ASR #16 gone
 * (opt/ra/smulxy_fusion.c).  Every shape here must give the plain C result:
 * bottom (int16_t)x and top x >> 16 / (int16_t)(x >> 16) halves in each
 * position, an accumulator, the q15 dot product over packed words, an
 * extension with a second use, the same extension on both sides, a source
 * redefined between its extension and the multiply, int16_t parameters. */
#include <stdint.h>
#include <stdio.h>

static volatile uint32_t in[] = {0x00000000u, 0x00010002u, 0x7fff8000u, 0x80007fffu, 0xffffffffu,
                                 0x12345678u, 0x9abcdef0u, 0x7f80ff01u, 0x80000000u, 0x0001ffffu};
#define N ((int)(sizeof(in) / sizeof(in[0])))

__attribute__((noinline)) int32_t bb(int32_t a, int32_t b) { return (int16_t)a * (int16_t)b; }
__attribute__((noinline)) int32_t bt(int32_t a, int32_t b) { return (int16_t)a * (b >> 16); }
__attribute__((noinline)) int32_t tb(int32_t a, int32_t b) { return (a >> 16) * (int16_t)b; }
__attribute__((noinline)) int32_t tt(int32_t a, int32_t b) { return (int16_t)(a >> 16) * (int16_t)(b >> 16); }
__attribute__((noinline)) int32_t mla_bb(int32_t a, int32_t b, int32_t c) { return c + (int16_t)a * (int16_t)b; }
__attribute__((noinline)) int32_t mla_tb(int32_t a, int32_t b, int32_t c) { return (a >> 16) * (int16_t)b + c; }
__attribute__((noinline)) int32_t mls_tt(int32_t a, int32_t b, int32_t c) { return c - (a >> 16) * (b >> 16); }
__attribute__((noinline)) int32_t short_params(int16_t a, int16_t b) { return a * b; }
__attribute__((noinline)) int32_t mixed_short(int16_t a, int32_t b) { return a * (b >> 16); }
__attribute__((noinline)) int32_t square(int32_t a) { int32_t h = (int16_t)a; return h * h; }

/* the extension is read again after the multiply: it stays */
__attribute__((noinline)) int32_t two_uses(int32_t a, int32_t b, int32_t *keep)
{
  int32_t h = (int16_t)a;
  int32_t p = h * (int16_t)b;
  *keep = h;
  return p;
}

/* the extended source changes before the multiply */
__attribute__((noinline)) int32_t redefined(int32_t a, int32_t b)
{
  int32_t h = (int16_t)a;
  a += 0x10000;
  return h * (a >> 16) + (int16_t)b;
}

__attribute__((noinline)) int32_t q15_dot(const volatile uint32_t *x, const volatile uint32_t *y, int n)
{
  int32_t s = 0;
  for (int i = 0; i < n; i++)
  {
    int32_t a = (int32_t)x[i], b = (int32_t)y[i];
    s += (int16_t)a * (int16_t)b;
    s += (a >> 16) * (b >> 16);
  }
  return s;
}

/* complex q15 multiply, real and imaginary parts */
__attribute__((noinline)) uint32_t q15_cmul(int32_t a, int32_t b)
{
  int32_t re = ((int16_t)a * (int16_t)b - (a >> 16) * (b >> 16)) >> 15;
  int32_t im = ((int16_t)a * (b >> 16) + (a >> 16) * (int16_t)b) >> 15;
  return ((uint32_t)im << 16) | ((uint32_t)re & 0xffffu);
}

static uint32_t h;
static void mix(uint32_t v)
{
  h = (h ^ v) * 16777619u;
}

int main(void)
{
  printf("bb(-3, 7) = %ld\n", (long)bb(-3, 7));
  printf("tb(0xfffe0000, 9) = %ld\n", (long)tb((int32_t)0xfffe0000u, 9));
  printf("mla_bb(0x8000, 0x8000, 1) = %ld\n", (long)mla_bb(0x8000, 0x8000, 1));
  printf("short_params(-32768, -32768) = %ld\n", (long)short_params(-32768, -32768));

  h = 2166136261u;
  for (int i = 0; i < N; i++)
    for (int j = 0; j < N; j++)
    {
      int32_t a = (int32_t)in[i], b = (int32_t)in[j], c = (int32_t)in[(i + j) % N];
      int32_t keep = 0;
      mix((uint32_t)bb(a, b));
      mix((uint32_t)bt(a, b));
      mix((uint32_t)tb(a, b));
      mix((uint32_t)tt(a, b));
      mix((uint32_t)mla_bb(a, b, c));
      mix((uint32_t)mla_tb(a, b, c));
      mix((uint32_t)mls_tt(a, b, c));
      mix((uint32_t)short_params((int16_t)a, (int16_t)b));
      mix((uint32_t)mixed_short((int16_t)a, b));
      mix((uint32_t)square(a));
      mix((uint32_t)two_uses(a, b, &keep));
      mix((uint32_t)keep);
      mix((uint32_t)redefined(a, b));
      mix(q15_cmul(a, b));
    }
  printf("hash %08lx\n", (unsigned long)h);
  printf("q15_dot %ld\n", (long)q15_dot(in, in + 1, N - 1));
  return 0;
}
