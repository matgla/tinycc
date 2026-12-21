/* generated: gen_loop_shapes.py 11 20 */
#include <stdio.h>
struct S { int lim; int *p; unsigned mul; short h; };
int A[32], B[32];
unsigned char C[32];
int G;
unsigned long long W;
__attribute__((noinline)) int touch(int x) { G += x & 3; return x ^ G; }
__attribute__((noinline)) unsigned mix(unsigned h, unsigned v) { return (h ^ v) * 16777619u + (h >> 13); }

__attribute__((noinline)) unsigned f0(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { long long i1 = 0;
    for (; i1 < (long long)(8) && !(((unsigned)a[(int)i1 & 15]) > 34u); i1 += 3) {
      h = mix(h, ((unsigned)*s->p));
    }
    h = mix(h, (unsigned)(int)i1);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f1(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { long long i0 = 0;
    for (; i0 < (long long)(s->lim); i0 += 1) {
      h += (s->mul ^ (unsigned)(int)i0);
      h = mix(h, ((unsigned)a[(int)i0 & 15]));
    }
    h = mix(h, (unsigned)(int)i0);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f2(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { unsigned char i0 = 0;
    while (i0 != (unsigned char)(n)) {
      h ^= (unsigned)touch((int)(((unsigned)G) & 0xffu));
      b[((int)i0 + 0) & 15] = (int)(((unsigned)a[(int)i0 & 15]) & 0xffffu);
      h = mix(h, ((unsigned)s->h * (unsigned)(int)i0));
      last = (int)(((unsigned)s->h * (unsigned)(int)i0) & 0x7fffu);
      i0 += 1;
    }
    h = mix(h, (unsigned)(int)i0);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f3(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { unsigned i2 = 0;
    for (;;) {
      if (!(i2 != (unsigned)(n) && !(a[(int)i2 & 15] < b[(int)i2 & 15]))) break;
      *s->p = (int)(((unsigned)C[(int)i2 & 31]) & 0xffu);
      if ((k * 37u + 3u) > 3u) h += ((unsigned)*s->p); else last ^= (int)(((unsigned)G) & 0xffu);
      last = (int)(((h >> 1)) & 0x7fffu);
      i2 += 1;
    }
    h = mix(h, (unsigned)(int)i2);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f4(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { int *i0 = a, *e0 = a + (n);
    for (; i0 < e0 && !(((((h >> 1))) % 5u) == 3u); i0++) {
      h = mix(h, (unsigned)*i0);
      h = mix(h, (s->mul ^ (unsigned)(int)(i0 - a)));
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f5(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { long long i2 = 0;
    if (i2 < (long long)(8)) do {
      if (((k * 44u + 3u) & 7) == 6) break;
      b[((int)i2 + 5) & 15] = (int)((k * 60u + 3u) & 0xffffu);
      if ((((unsigned)last) & 7) == 7) { i2 += 2; continue; }
      if (((unsigned)G) > 6u) h += (k * 63u + 3u); else last ^= (int)(((unsigned)(W >> 25)) & 0xffu);
      i2 += 2;
    } while (i2 < (long long)(8));
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f6(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { int i0 = (int)(s->lim);
    for (; i0 > 0 && touch((int)i0 & 7) != 4; i0--) {
      G = (int)((s->mul ^ (unsigned)(int)i0) & 0xffu);
      b[((int)i0 + 15) & 15] = (int)(((unsigned)(W >> 27)) & 0xffffu);
      h = mix(h, ((unsigned)G));
    }
    h = mix(h, (unsigned)(int)i0);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f7(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { int *i2 = a, *e2 = a + (8);
    for (; i2 < e2; i2++) {
      h = mix(h, (unsigned)*i2);
      h = mix(h, ((unsigned)(W >> 34)));
      h ^= (unsigned)touch((int)(((unsigned)a[(int)(i2 - a) & 15]) & 0xffu));
      C[((unsigned)G) & 31] = (unsigned char)h;
      if (((unsigned)(int)(i2 - a)) > 16u) break;
    }
    h = mix(h, (unsigned)(int)(i2 - a));
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f8(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { short i1 = 0;
    while (i1 < (short)(n) && !((s->mul ^ (unsigned)(int)i1) > 26u)) {
      switch ((int)i1 & 3) { case 0: h += 5; break; case 1: h ^= ((unsigned)*s->p); break; case 2: last++; break; default: h = mix(h, k); }
      h += (k * 27u + 3u);
      i1 += 3;
    }
    h = mix(h, (unsigned)(int)i1);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f9(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { short i0 = 0;
    for (;;) {
      if (!(i0 < (short)(n) && !(((s->mul ^ (unsigned)(int)i0) & 7) == 0))) break;
      h += ((unsigned)b[((int)i0 + 5) & 15]);
      b[((int)i0 + 3) & 15] = (int)(((unsigned)(W >> 4)) & 0xffffu);
      i0 += 2;
    }
    h = mix(h, (unsigned)(int)i0);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f10(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { unsigned char i1 = 0;
    if (i1 < (unsigned char)((n & 7))) do {
      b[((int)i1 + 3) & 15] = (int)(((unsigned)C[(int)i1 & 31]) & 0xffffu);
      switch ((int)i1 & 3) { case 0: h += 5; break; case 1: h ^= (k * 58u + 3u); break; case 2: last++; break; default: h = mix(h, k); }
      switch ((int)i1 & 3) { case 0: h += 5; break; case 1: h ^= ((unsigned)G); break; case 2: last++; break; default: h = mix(h, k); }
      i1 += 1;
    } while (i1 < (unsigned char)((n & 7)) && !((k * 49u + 3u) > 38u));
    h = mix(h, (unsigned)(int)i1);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f11(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { int *i1 = a, *e1 = a + (n);
    for (;;) {
      if (!(i1 != e1)) break;
      h = mix(h, (unsigned)*i1);
      { unsigned i0 = 0;
        for (;;) {
          if (!(i0 != (unsigned)(n))) break;
          C[((h >> 5)) & 31] = (unsigned char)h;
          b[((int)i0 + 9) & 15] = (int)(((unsigned)s->h * (unsigned)(int)i0) & 0xffffu);
          h = mix(h, ((unsigned)*s->p));
          i0 += 1;
        }
      }
      i1++;
    }
    h = mix(h, (unsigned)(int)(i1 - a));
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f12(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { short i2 = 0;
    for (;;) {
      if (!(i2 < (short)(n))) break;
      if (a[(int)i2 & 15] < b[(int)i2 & 15]) h += ((unsigned)(W >> 17)); else last ^= (int)(((h >> 4)) & 0xffu);
      h += ((unsigned)s->lim);
      i2 += 2;
    }
    h = mix(h, (unsigned)(int)i2);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f13(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { long long i0 = 0;
    for (;;) {
      if (!(i0 != (long long)(n))) break;
      if (((((unsigned)s->h * (unsigned)(int)i0)) % 5u) == 4u) { i0 += 1; continue; }
      if (a[(int)i0 & 15] < b[(int)i0 & 15]) h += ((unsigned)s->h * (unsigned)(int)i0); else last ^= (int)(((unsigned)*s->p) & 0xffu);
      h += ((unsigned)*s->p);
      i0 += 1;
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f14(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { short i0 = 0;
    for (;;) {
      if (!(i0 < (short)((n & 7)) && touch((int)i0 & 7) != 0)) break;
      h ^= (unsigned)touch((int)(((unsigned)a[(int)i0 & 15]) & 0xffu));
      i0 += 2;
    }
    h = mix(h, (unsigned)(int)i0);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f15(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { short i0 = (short)(n);
    if (i0 > 0) do {
      if ((((k * 90u + 3u)) % 5u) == 3u) { i0--; continue; }
      i0--;
    } while (i0 > 0 && touch((int)i0 & 7) != 6);
    h = mix(h, (unsigned)(int)i0);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f16(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { int i1 = 0;
    if (i1 != (int)(n)) do {
      h = mix(h, ((unsigned)G));
      if (((((unsigned)G)) % 5u) == 2u) { i1 += 1; continue; }
      { unsigned i0 = 0;
        for (;;) {
          if (!(i0 < (unsigned)((n & 7)) && touch((int)i0 & 7) != 7)) break;
          h ^= (unsigned)touch((int)((k * 5u + 3u) & 0xffu));
          i0 += 1;
        }
      }
      h = mix(h, (s->mul ^ (unsigned)(int)i1));
      i1 += 1;
    } while (i1 != (int)(n));
    h = mix(h, (unsigned)(int)i1);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f17(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { short i0 = (short)(n);
    while (i0 > 0) {
      b[((int)i0 + 12) & 15] = (int)(((h >> 7)) & 0xffffu);
      h = mix(h, ((unsigned)last));
      i0--;
    }
    h = mix(h, (unsigned)(int)i0);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f18(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { short i1 = 0;
    if (i1 < (short)(s->lim)) do {
      *s->p = (int)(((unsigned)*s->p) & 0xffu);
      if (((unsigned)*s->p) > 12u) { i1 += 1; continue; }
      W += (unsigned long long)((unsigned)(W >> 16)) << 7;
      W += (unsigned long long)((unsigned)last) << 7;
      i1 += 1;
    } while (i1 < (short)(s->lim));
    h = mix(h, (unsigned)(int)i1);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f19(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { int *i2 = a, *e2 = a + ((n & 7));
    while (i2 < e2) {
      h = mix(h, (unsigned)*i2);
      h ^= (unsigned)touch((int)(((h >> 1)) & 0xffu));
      last = (int)(((unsigned)b[((int)(i2 - a) + 7) & 15]) & 0x7fffu);
      h ^= (unsigned)touch((int)(((unsigned)b[((int)(i2 - a) + 2) & 15]) & 0xffu));
      i2++;
    }
  }
  return mix(h, (unsigned)last);
}
static unsigned (*const F[])(int *, int *, struct S *, int, unsigned) = {f0, f1, f2, f3, f4, f5, f6, f7, f8, f9, f10, f11, f12, f13, f14, f15, f16, f17, f18, f19};
static const signed char N[] = {0, 1, 2, 3, 7, 16};
int main(void)
{
  for (unsigned f = 0; f < sizeof F / sizeof *F; f++) {
    unsigned t = 2166136261u;
    for (unsigned v = 0; v < sizeof N; v++)
      for (int alias = 0; alias < 2; alias++) {
        for (int i = 0; i < 32; i++) { A[i] = i * 37 % 23 - 5; B[i] = i * 11 % 17; C[i] = (unsigned char)(i * 29); }
        G = 5; W = 0x123456789abcull;
        struct S s = {N[v] & 7, alias ? &B[3] : &A[20], 0x9e3779b9u, (short)-7};
        t = mix(t, F[f](A, alias ? A : B, &s, N[v], v * 77u + 1u));
        for (int i = 0; i < 32; i++) t = mix(t, (unsigned)(A[i] + 3 * B[i] + 7 * C[i]));
        t = mix(t, (unsigned)G + (unsigned)W);
      }
    printf("f%u %08x\n", f, t);
  }
  return 0;
}
