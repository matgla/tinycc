/* generated: gen_loop_shapes.py 12 20 */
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
  { short i1 = (short)(n);
    for (; i1 > 0; i1--) {
      if (((((unsigned)a[(int)i1 & 15])) % 5u) == 3u) h += ((unsigned)(int)i1); else last ^= (int)(((unsigned)*s->p) & 0xffu);
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f1(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { int *i1 = a, *e1 = a + (n);
    while (i1 < e1) {
      h = mix(h, (unsigned)*i1);
      switch ((int)(i1 - a) & 3) { case 0: h += 5; break; case 1: h ^= ((unsigned)G); break; case 2: last++; break; default: h = mix(h, k); }
      i1++;
    }
    h = mix(h, (unsigned)(int)(i1 - a));
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f2(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { int *i2 = a, *e2 = a + ((n & 7));
    for (; i2 != e2; i2++) {
      h = mix(h, (unsigned)*i2);
      h += ((unsigned)*s->p);
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f3(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { short i2 = 0;
    for (; i2 < (short)(n) && touch((int)i2 & 7) != 0; i2 += 3) {
      h = mix(h, (k * 56u + 3u));
    }
    h = mix(h, (unsigned)(int)i2);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f4(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { long long i0 = 0;
    if (i0 < (long long)(n)) do {
      b[((int)i0 + 8) & 15] = (int)(((unsigned)C[(int)i0 & 31]) & 0xffffu);
      h ^= (unsigned)touch((int)((s->mul ^ (unsigned)(int)i0) & 0xffu));
      i0 += 2;
    } while (i0 < (long long)(n));
    h = mix(h, (unsigned)(int)i0);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f5(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { int *i0 = a, *e0 = a + (n);
    if (i0 != e0) do {
      h = mix(h, (unsigned)*i0);
      b[((int)(i0 - a) + 6) & 15] = (int)(((unsigned)b[((int)(i0 - a) + 13) & 15]) & 0xffffu);
      W += (unsigned long long)((unsigned)s->h * (unsigned)(int)(i0 - a)) << 7;
      *s->p = (int)((s->mul ^ (unsigned)(int)(i0 - a)) & 0xffu);
      i0++;
    } while (i0 != e0);
    h = mix(h, (unsigned)(int)(i0 - a));
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f6(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { long long i1 = 0;
    for (;;) {
      if (!(i1 < (long long)(s->lim))) break;
      if (((h >> 7)) > 16u) { i1 += 1; continue; }
      h = mix(h, ((unsigned)C[(int)i1 & 31]));
      h = mix(h, ((unsigned)s->lim));
      i1 += 1;
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f7(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { int *i0 = a, *e0 = a + ((n & 7));
    while (i0 < e0) {
      h = mix(h, (unsigned)*i0);
      C[(s->mul ^ (unsigned)(int)(i0 - a)) & 31] = (unsigned char)h;
      G = (int)(((unsigned)(W >> 31)) & 0xffu);
      last = (int)((s->mul ^ (unsigned)(int)(i0 - a)) & 0x7fffu);
      h ^= (unsigned)touch((int)(((unsigned)(int)(i0 - a)) & 0xffu));
      i0++;
    }
    h = mix(h, (unsigned)(int)(i0 - a));
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f8(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { int i1 = (int)(n);
    if (i1 > 0) do {
      b[((int)i1 + 3) & 15] = (int)(((unsigned)(int)i1) & 0xffffu);
      h += ((unsigned)last);
      i1--;
    } while (i1 > 0 && touch((int)i1 & 7) != 0);
    h = mix(h, (unsigned)(int)i1);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f9(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { short i1 = 0;
    for (;;) {
      if (!(i1 < (short)((n & 7)))) break;
      last = (int)(((unsigned)*s->p) & 0x7fffu);
      b[((int)i1 + 11) & 15] = (int)(((unsigned)b[((int)i1 + 11) & 15]) & 0xffffu);
      i1 += 2;
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f10(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { short i0 = 0;
    while (i0 != (short)((n & 7))) {
      h += ((unsigned)s->h * (unsigned)(int)i0);
      h = mix(h, ((unsigned)b[((int)i0 + 15) & 15]));
      i0 += 1;
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f11(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { unsigned char i1 = 0;
    if (i1 < (unsigned char)(8)) do {
      if (((unsigned)(W >> 7)) > 35u) { i1 += 1; continue; }
      h = mix(h, ((unsigned)*s->p));
      { unsigned i0 = (unsigned)(n);
        for (;;) {
          if (!(i0 > 0)) break;
          G = (int)(((unsigned)*s->p) & 0xffu);
          h = mix(h, (s->mul ^ (unsigned)(int)i0));
          b[((int)i0 + 12) & 15] = (int)(((h >> 1)) & 0xffffu);
          last = (int)(((unsigned)(int)i0) & 0x7fffu);
          i0--;
        }
        h = mix(h, (unsigned)(int)i0);
      }
      { unsigned i0 = (unsigned)((n & 7));
        if (i0 > 0) do {
          b[((int)i0 + 3) & 15] = (int)(((unsigned)*s->p) & 0xffffu);
          h = mix(h, ((unsigned)s->h * (unsigned)(int)i0));
          W += (unsigned long long)((unsigned)C[(int)i0 & 31]) << 7;
          i0--;
        } while (i0 > 0);
      }
      i1 += 1;
    } while (i1 < (unsigned char)(8));
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f12(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { int i0 = (int)(n);
    for (;;) {
      if (!(i0 > 0 && touch((int)i0 & 7) != 1)) break;
      h = mix(h, ((unsigned)(W >> 34)));
      if (a[(int)i0 & 15] < b[(int)i0 & 15]) { i0--; continue; }
      if ((((h >> 2)) & 7) == 6) break;
      h += ((unsigned)b[((int)i0 + 15) & 15]);
      i0--;
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f13(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { long long i1 = 0;
    while (i1 < (long long)(n) && !(((unsigned)C[(int)i1 & 31]) > 17u)) {
      if (((((unsigned)a[(int)i1 & 15])) % 5u) == 1u) h += ((unsigned)a[(int)i1 & 15]); else last ^= (int)(((unsigned)s->lim) & 0xffu);
      i1 += 2;
    }
    h = mix(h, (unsigned)(int)i1);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f14(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { int i1 = 0;
    for (; i1 < (int)(3); i1 += 3) {
      h += ((unsigned)last);
      h = mix(h, ((unsigned)last));
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f15(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { short i1 = (short)(s->lim);
    if (i1 > 0) do {
      h = mix(h, ((unsigned)s->lim));
      h += ((unsigned)(W >> 13));
      switch ((int)i1 & 3) { case 0: h += 5; break; case 1: h ^= ((unsigned)a[(int)i1 & 15]); break; case 2: last++; break; default: h = mix(h, k); }
      i1--;
    } while (i1 > 0);
    h = mix(h, (unsigned)(int)i1);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f16(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { int *i2 = a, *e2 = a + (n);
    for (;;) {
      if (!(i2 < e2)) break;
      h = mix(h, (unsigned)*i2);
      h = mix(h, ((unsigned)C[(int)(i2 - a) & 31]));
      i2++;
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f17(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { int *i1 = a, *e1 = a + (n);
    for (;;) {
      if (!(i1 != e1)) break;
      h = mix(h, (unsigned)*i1);
      if (((unsigned)s->lim) > 33u) h += ((unsigned)s->h * (unsigned)(int)(i1 - a)); else last ^= (int)(((unsigned)b[((int)(i1 - a) + 13) & 15]) & 0xffu);
      if (a[(int)(i1 - a) & 15] < b[(int)(i1 - a) & 15]) h += ((unsigned)(int)(i1 - a)); else last ^= (int)(((unsigned)C[(int)(i1 - a) & 31]) & 0xffu);
      i1++;
    }
    h = mix(h, (unsigned)(int)(i1 - a));
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f18(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { unsigned i0 = 0;
    while (i0 < (unsigned)(n)) {
      h ^= (unsigned)touch((int)(((unsigned)C[(int)i0 & 31]) & 0xffu));
      h = mix(h, ((unsigned)(W >> 27)));
      if (((unsigned)s->lim) > 30u) { i0 += 1; continue; }
      C[((unsigned)(int)i0) & 31] = (unsigned char)h;
      i0 += 1;
    }
    h = mix(h, (unsigned)(int)i0);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f19(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { short i2 = (short)(n);
    if (i2 > 0) do {
      { unsigned char i1 = 0;
        for (; i1 < (unsigned char)((n & 7)) && touch((int)i1 & 7) != 1; i1 += 2) {
          if (((((unsigned)G)) % 5u) == 2u) continue;
          h = mix(h, ((unsigned)last));
          h += ((unsigned)(int)i1);
        }
        h = mix(h, (unsigned)(int)i1);
      }
      { long long i1 = 0;
        for (; i1 < (long long)(2) && !(a[(int)i1 & 15] < b[(int)i1 & 15]); i1 += 2) {
          h = mix(h, ((unsigned)C[(int)i1 & 31]));
          *s->p = (int)(((unsigned)b[((int)i1 + 13) & 15]) & 0xffu);
          if (((unsigned)a[(int)i1 & 15]) > 14u) h += ((unsigned)*s->p); else last ^= (int)(((unsigned)s->h * (unsigned)(int)i1) & 0xffu);
          if ((((k * 57u + 3u)) % 5u) == 1u) h += ((unsigned)s->h * (unsigned)(int)i1); else last ^= (int)(((unsigned)*s->p) & 0xffu);
        }
      }
      switch ((int)i2 & 3) { case 0: h += 5; break; case 1: h ^= ((unsigned)a[(int)i2 & 15]); break; case 2: last++; break; default: h = mix(h, k); }
      i2--;
    } while (i2 > 0);
    h = mix(h, (unsigned)(int)i2);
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
