/* generated: gen_loop_shapes.py 14 20 */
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
  { long long i0 = 0;
    for (; i0 != (long long)(n) && touch((int)i0 & 7) != 0; i0 += 1) {
      h ^= (unsigned)touch((int)((k * 6u + 3u) & 0xffu));
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f1(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { unsigned char i1 = 0;
    for (; i1 < (unsigned char)((n & 7)); i1 += 1) {
      switch ((int)i1 & 3) { case 0: h += 5; break; case 1: h ^= ((unsigned)G); break; case 2: last++; break; default: h = mix(h, k); }
      if ((((unsigned)s->lim) & 7) == 7) h += ((unsigned)G); else last ^= (int)(((unsigned)(int)i1) & 0xffu);
    }
    h = mix(h, (unsigned)(int)i1);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f2(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { short i2 = 0;
    while (i2 != (short)(n)) {
      W += (unsigned long long)((h >> 4)) << 7;
      last = (int)(((unsigned)C[(int)i2 & 31]) & 0x7fffu);
      h ^= (unsigned)touch((int)(((unsigned)G) & 0xffu));
      i2 += 1;
    }
    h = mix(h, (unsigned)(int)i2);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f3(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { long long i1 = (long long)(6);
    if (i1 > 0) do {
      if (a[(int)i1 & 15] < b[(int)i1 & 15]) { i1--; continue; }
      h = mix(h, (s->mul ^ (unsigned)(int)i1));
      h = mix(h, ((unsigned)(int)i1));
      { int *i0 = a, *e0 = a + (n);
        for (;;) {
          if (!(i0 != e0)) break;
          h = mix(h, (unsigned)*i0);
          last = (int)(((unsigned)s->lim) & 0x7fffu);
          h ^= (unsigned)touch((int)(((h >> 8)) & 0xffu));
          h = mix(h, (s->mul ^ (unsigned)(int)(i0 - a)));
          i0++;
        }
        h = mix(h, (unsigned)(int)(i0 - a));
      }
      i1--;
    } while (i1 > 0 && touch((int)i1 & 7) != 4);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f4(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { unsigned i1 = (unsigned)(1);
    while (i1 > 0 && touch((int)i1 & 7) != 1) {
      if (((unsigned)G) > 34u) break;
      b[((int)i1 + 15) & 15] = (int)(((unsigned)(int)i1) & 0xffffu);
      G = (int)(((unsigned)*s->p) & 0xffu);
      i1--;
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f5(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { unsigned i2 = 0;
    if (i2 != (unsigned)(n)) do {
      { unsigned i1 = 0;
        for (; i1 != (unsigned)((n & 7)) && touch((int)i1 & 7) != 1; i1 += 1) {
          h += ((unsigned)G);
          last = (int)(((unsigned)a[(int)i1 & 15]) & 0x7fffu);
        }
      }
      last = (int)(((unsigned)last) & 0x7fffu);
      i2 += 1;
    } while (i2 != (unsigned)(n));
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f6(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { short i2 = 0;
    for (;;) {
      if (!(i2 < (short)((n & 7)) && !(((((unsigned)G)) % 5u) == 1u))) break;
      switch ((int)i2 & 3) { case 0: h += 5; break; case 1: h ^= ((unsigned)last); break; case 2: last++; break; default: h = mix(h, k); }
      if ((((h >> 4)) & 7) == 0) h += ((unsigned)*s->p); else last ^= (int)(((unsigned)b[((int)i2 + 4) & 15]) & 0xffu);
      h = mix(h, ((unsigned)G));
      i2 += 2;
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f7(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { int i2 = (int)(n);
    for (;;) {
      if (!(i2 > 0)) break;
      if (a[(int)i2 & 15] < b[(int)i2 & 15]) break;
      last = (int)((s->mul ^ (unsigned)(int)i2) & 0x7fffu);
      b[((int)i2 + 11) & 15] = (int)(((unsigned)a[(int)i2 & 15]) & 0xffffu);
      i2--;
    }
    h = mix(h, (unsigned)(int)i2);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f8(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { int *i2 = a, *e2 = a + (s->lim);
    for (; i2 < e2; i2++) {
      h = mix(h, (unsigned)*i2);
      { unsigned i1 = 0;
        while (i1 < (unsigned)(n)) {
          { int *i0 = a, *e0 = a + (n);
            for (;;) {
              if (!(i0 != e0 && !(((unsigned)s->lim) > 30u))) break;
              h = mix(h, (unsigned)*i0);
              if (a[(int)(i0 - a) & 15] < b[(int)(i0 - a) & 15]) h += ((unsigned)b[((int)(i0 - a) + 15) & 15]); else last ^= (int)(((unsigned)b[((int)(i0 - a) + 10) & 15]) & 0xffu);
              C[((unsigned)last) & 31] = (unsigned char)h;
              last = (int)(((unsigned)s->lim) & 0x7fffu);
              i0++;
            }
          }
          W += (unsigned long long)((h >> 1)) << 7;
          if (((s->mul ^ (unsigned)(int)i1) & 7) == 5) break;
          b[((int)i1 + 9) & 15] = (int)(((unsigned)C[(int)i1 & 31]) & 0xffffu);
          i1 += 1;
        }
      }
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f9(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { short i1 = 0;
    for (;;) {
      if (!(i1 < (short)(n))) break;
      h = mix(h, ((unsigned)a[(int)i1 & 15]));
      h += ((unsigned)(int)i1);
      h ^= (unsigned)touch((int)((s->mul ^ (unsigned)(int)i1) & 0xffu));
      i1 += 1;
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f10(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { short i1 = (short)(5);
    while (i1 > 0 && !(((unsigned)s->lim) > 8u)) {
      *s->p = (int)(((unsigned)b[((int)i1 + 15) & 15]) & 0xffu);
      i1--;
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f11(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { int i0 = 0;
    while (i0 < (int)(n)) {
      last = (int)((s->mul ^ (unsigned)(int)i0) & 0x7fffu);
      h ^= (unsigned)touch((int)(((unsigned)(int)i0) & 0xffu));
      if (((k * 65u + 3u) & 7) == 1) h += ((unsigned)G); else last ^= (int)(((unsigned)s->h * (unsigned)(int)i0) & 0xffu);
      i0 += 1;
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f12(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { unsigned i1 = 0;
    if (i1 < (unsigned)(n)) do {
      if (((unsigned)s->h * (unsigned)(int)i1) > 4u) break;
      i1 += 1;
    } while (i1 < (unsigned)(n));
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f13(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { int i2 = 0;
    if (i2 < (int)(n)) do {
      if ((((unsigned)C[(int)i2 & 31]) & 7) == 4) { i2 += 1; continue; }
      i2 += 1;
    } while (i2 < (int)(n));
    h = mix(h, (unsigned)(int)i2);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f14(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { unsigned i1 = 0;
    for (; i1 < (unsigned)((n & 7)) && touch((int)i1 & 7) != 7; i1 += 1) {
      switch ((int)i1 & 3) { case 0: h += 5; break; case 1: h ^= ((h >> 4)); break; case 2: last++; break; default: h = mix(h, k); }
      h = mix(h, ((unsigned)s->lim));
      { int *i0 = a, *e0 = a + (2);
        if (i0 != e0) do {
          h = mix(h, (unsigned)*i0);
          if (((((unsigned)G)) % 5u) == 1u) h += ((unsigned)last); else last ^= (int)(((unsigned)s->h * (unsigned)(int)(i0 - a)) & 0xffu);
          if (((((unsigned)*s->p)) % 5u) == 4u) break;
          if (a[(int)(i0 - a) & 15] < b[(int)(i0 - a) & 15]) h += ((unsigned)last); else last ^= (int)((s->mul ^ (unsigned)(int)(i0 - a)) & 0xffu);
          h += ((unsigned)G);
          i0++;
        } while (i0 != e0);
        h = mix(h, (unsigned)(int)(i0 - a));
      }
      b[((int)i1 + 3) & 15] = (int)(((unsigned)s->lim) & 0xffffu);
    }
    h = mix(h, (unsigned)(int)i1);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f15(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { int i1 = 0;
    while (i1 < (int)((n & 7)) && touch((int)i1 & 7) != 0) {
      b[((int)i1 + 4) & 15] = (int)(((unsigned)a[(int)i1 & 15]) & 0xffffu);
      i1 += 2;
    }
    h = mix(h, (unsigned)(int)i1);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f16(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { int *i1 = a, *e1 = a + (s->lim);
    if (i1 != e1) do {
      h = mix(h, (unsigned)*i1);
      last = (int)(((unsigned)a[(int)(i1 - a) & 15]) & 0x7fffu);
      i1++;
    } while (i1 != e1 && touch((int)(i1 - a) & 7) != 8);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f17(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { long long i2 = 0;
    for (; i2 < (long long)(n); i2 += 3) {
      if (a[(int)i2 & 15] < b[(int)i2 & 15]) break;
      if ((((unsigned)G) & 7) == 5) break;
      h ^= (unsigned)touch((int)((s->mul ^ (unsigned)(int)i2) & 0xffu));
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f18(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { int *i1 = a, *e1 = a + (s->lim);
    for (;;) {
      if (!(i1 != e1)) break;
      h = mix(h, (unsigned)*i1);
      *s->p = (int)(((unsigned)a[(int)(i1 - a) & 15]) & 0xffu);
      h = mix(h, ((unsigned)(W >> 32)));
      i1++;
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f19(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { long long i0 = (long long)(n);
    while (i0 > 0 && touch((int)i0 & 7) != 3) {
      h += ((unsigned)a[(int)i0 & 15]);
      h += ((unsigned)b[((int)i0 + 4) & 15]);
      b[((int)i0 + 2) & 15] = (int)(((unsigned)G) & 0xffffu);
      h = mix(h, ((h >> 8)));
      i0--;
    }
    h = mix(h, (unsigned)(int)i0);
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
