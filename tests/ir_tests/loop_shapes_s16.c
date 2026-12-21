/* generated: gen_loop_shapes.py 16 20 */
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
  { unsigned char i1 = (unsigned char)(n);
    for (;;) {
      if (!(i1 > 0)) break;
      h += ((unsigned)(W >> 26));
      h = mix(h, ((h >> 7)));
      h = mix(h, ((unsigned)a[(int)i1 & 15]));
      i1--;
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f1(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { long long i0 = (long long)(n);
    while (i0 > 0) {
      last = (int)(((unsigned)s->h * (unsigned)(int)i0) & 0x7fffu);
      last = (int)(((unsigned)*s->p) & 0x7fffu);
      h = mix(h, ((unsigned)(int)i0));
      if ((((unsigned)b[((int)i0 + 1) & 15]) & 7) == 4) { i0--; continue; }
      i0--;
    }
    h = mix(h, (unsigned)(int)i0);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f2(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { unsigned char i2 = (unsigned char)(n);
    while (i2 > 0) {
      h = mix(h, (s->mul ^ (unsigned)(int)i2));
      h += ((unsigned)s->h * (unsigned)(int)i2);
      b[((int)i2 + 3) & 15] = (int)(((unsigned)C[(int)i2 & 31]) & 0xffffu);
      if (((unsigned)(int)i2) > 29u) h += ((unsigned)s->lim); else last ^= (int)(((unsigned)G) & 0xffu);
      i2--;
    }
    h = mix(h, (unsigned)(int)i2);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f3(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { int *i0 = a, *e0 = a + (n);
    for (;;) {
      if (!(i0 != e0 && !(((unsigned)C[(int)(i0 - a) & 31]) > 34u))) break;
      h = mix(h, (unsigned)*i0);
      h = mix(h, (k * 98u + 3u));
      h = mix(h, ((unsigned)b[((int)(i0 - a) + 2) & 15]));
      h = mix(h, ((unsigned)*s->p));
      i0++;
    }
    h = mix(h, (unsigned)(int)(i0 - a));
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f4(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { int i1 = (int)(n);
    for (;;) {
      if (!(i1 > 0 && touch((int)i1 & 7) != 5)) break;
      if (((((unsigned)(int)i1)) % 5u) == 1u) { i1--; continue; }
      h += (s->mul ^ (unsigned)(int)i1);
      h = mix(h, ((unsigned)b[((int)i1 + 12) & 15]));
      i1--;
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f5(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { unsigned i0 = 0;
    while (i0 < (unsigned)(s->lim)) {
      b[((int)i0 + 8) & 15] = (int)(((unsigned)a[(int)i0 & 15]) & 0xffffu);
      i0 += 3;
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f6(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { short i2 = 0;
    for (;;) {
      if (!(i2 < (short)(n))) break;
      switch ((int)i2 & 3) { case 0: h += 5; break; case 1: h ^= ((unsigned)*s->p); break; case 2: last++; break; default: h = mix(h, k); }
      i2 += 3;
    }
    h = mix(h, (unsigned)(int)i2);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f7(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { short i1 = 0;
    for (;;) {
      if (!(i1 < (short)(n))) break;
      if ((((unsigned)b[((int)i1 + 7) & 15]) & 7) == 3) { i1 += 1; continue; }
      switch ((int)i1 & 3) { case 0: h += 5; break; case 1: h ^= ((unsigned)last); break; case 2: last++; break; default: h = mix(h, k); }
      { short i0 = (short)(n);
        if (i0 > 0) do {
          last = (int)((k * 7u + 3u) & 0x7fffu);
          last = (int)((k * 56u + 3u) & 0x7fffu);
          i0--;
        } while (i0 > 0);
        h = mix(h, (unsigned)(int)i0);
      }
      if (((unsigned)s->h * (unsigned)(int)i1) > 8u) h += ((unsigned)(int)i1); else last ^= (int)(((unsigned)last) & 0xffu);
      i1 += 1;
    }
    h = mix(h, (unsigned)(int)i1);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f8(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { unsigned i0 = (unsigned)((n & 7));
    if (i0 > 0) do {
      if (((unsigned)s->h * (unsigned)(int)i0) > 38u) h += ((unsigned)last); else last ^= (int)(((unsigned)b[((int)i0 + 14) & 15]) & 0xffu);
      i0--;
    } while (i0 > 0);
    h = mix(h, (unsigned)(int)i0);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f9(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { int i1 = 0;
    if (i1 < (int)(n)) do {
      { int *i0 = a, *e0 = a + ((n & 7));
        for (; i0 != e0 && !(((unsigned)b[((int)(i0 - a) + 13) & 15]) > 24u); i0++) {
          h = mix(h, (unsigned)*i0);
          C[((h >> 4)) & 31] = (unsigned char)h;
          last = (int)(((unsigned)(W >> 38)) & 0x7fffu);
          *s->p = (int)(((unsigned)*s->p) & 0xffu);
          last = (int)((s->mul ^ (unsigned)(int)(i0 - a)) & 0x7fffu);
        }
        h = mix(h, (unsigned)(int)(i0 - a));
      }
      if (((s->mul ^ (unsigned)(int)i1) & 7) == 7) { i1 += 1; continue; }
      h += ((unsigned)C[(int)i1 & 31]);
      last = (int)(((h >> 6)) & 0x7fffu);
      i1 += 1;
    } while (i1 < (int)(n));
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f10(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { unsigned char i0 = 0;
    while (i0 < (unsigned char)(s->lim) && touch((int)i0 & 7) != 4) {
      if (((unsigned)C[(int)i0 & 31]) > 21u) { i0 += 3; continue; }
      if (a[(int)i0 & 15] < b[(int)i0 & 15]) break;
      if (a[(int)i0 & 15] < b[(int)i0 & 15]) h += ((unsigned)last); else last ^= (int)(((unsigned)s->lim) & 0xffu);
      if ((((k * 67u + 3u)) % 5u) == 1u) break;
      i0 += 3;
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f11(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { unsigned char i1 = (unsigned char)((n & 7));
    while (i1 > 0) {
      h = mix(h, ((unsigned)a[(int)i1 & 15]));
      i1--;
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f12(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { unsigned i2 = (unsigned)(n);
    for (; i2 > 0; i2--) {
      switch ((int)i2 & 3) { case 0: h += 5; break; case 1: h ^= ((unsigned)(int)i2); break; case 2: last++; break; default: h = mix(h, k); }
      h ^= (unsigned)touch((int)(((unsigned)b[((int)i2 + 1) & 15]) & 0xffu));
      if (a[(int)i2 & 15] < b[(int)i2 & 15]) h += ((unsigned)G); else last ^= (int)(((unsigned)*s->p) & 0xffu);
    }
    h = mix(h, (unsigned)(int)i2);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f13(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { unsigned i1 = (unsigned)(n);
    for (; i1 > 0 && touch((int)i1 & 7) != 7; i1--) {
      if (a[(int)i1 & 15] < b[(int)i1 & 15]) h += ((unsigned)*s->p); else last ^= (int)((k * 76u + 3u) & 0xffu);
      switch ((int)i1 & 3) { case 0: h += 5; break; case 1: h ^= ((unsigned)(int)i1); break; case 2: last++; break; default: h = mix(h, k); }
      switch ((int)i1 & 3) { case 0: h += 5; break; case 1: h ^= ((h >> 4)); break; case 2: last++; break; default: h = mix(h, k); }
    }
    h = mix(h, (unsigned)(int)i1);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f14(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { int *i1 = a, *e1 = a + ((n & 7));
    for (;;) {
      if (!(i1 < e1 && !(((unsigned)C[(int)(i1 - a) & 31]) > 11u))) break;
      h = mix(h, (unsigned)*i1);
      if (a[(int)(i1 - a) & 15] < b[(int)(i1 - a) & 15]) break;
      switch ((int)(i1 - a) & 3) { case 0: h += 5; break; case 1: h ^= ((unsigned)a[(int)(i1 - a) & 15]); break; case 2: last++; break; default: h = mix(h, k); }
      switch ((int)(i1 - a) & 3) { case 0: h += 5; break; case 1: h ^= (s->mul ^ (unsigned)(int)(i1 - a)); break; case 2: last++; break; default: h = mix(h, k); }
      i1++;
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f15(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { int i0 = 0;
    if (i0 < (int)((n & 7))) do {
      if (a[(int)i0 & 15] < b[(int)i0 & 15]) break;
      b[((int)i0 + 14) & 15] = (int)((k * 93u + 3u) & 0xffffu);
      b[((int)i0 + 9) & 15] = (int)(((unsigned)s->lim) & 0xffffu);
      last = (int)((s->mul ^ (unsigned)(int)i0) & 0x7fffu);
      i0 += 1;
    } while (i0 < (int)((n & 7)));
    h = mix(h, (unsigned)(int)i0);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f16(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { int *i0 = a, *e0 = a + ((n & 7));
    for (; i0 < e0; i0++) {
      h = mix(h, (unsigned)*i0);
      last = (int)(((unsigned)b[((int)(i0 - a) + 5) & 15]) & 0x7fffu);
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f17(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { unsigned i2 = (unsigned)(n);
    for (; i2 > 0 && touch((int)i2 & 7) != 8; i2--) {
      { int i1 = 0;
        for (; i1 < (int)(n); i1 += 3) {
          h = mix(h, ((h >> 5)));
        }
        h = mix(h, (unsigned)(int)i1);
      }
    }
    h = mix(h, (unsigned)(int)i2);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f18(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { long long i0 = (long long)(n);
    while (i0 > 0 && !(((k * 48u + 3u) & 7) == 7)) {
      h ^= (unsigned)touch((int)(((unsigned)*s->p) & 0xffu));
      i0--;
    }
    h = mix(h, (unsigned)(int)i0);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f19(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { short i0 = (short)(n);
    if (i0 > 0) do {
      W += (unsigned long long)((unsigned)G) << 7;
      if (a[(int)i0 & 15] < b[(int)i0 & 15]) break;
      i0--;
    } while (i0 > 0);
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
