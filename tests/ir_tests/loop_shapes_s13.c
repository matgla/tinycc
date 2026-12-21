/* generated: gen_loop_shapes.py 13 20 */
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
  { short i1 = 0;
    while (i1 < (short)(s->lim)) {
      { long long i0 = 0;
        while (i0 < (long long)(s->lim)) {
          *s->p = (int)(((unsigned)a[(int)i0 & 15]) & 0xffu);
          if (((unsigned)b[((int)i0 + 4) & 15]) > 26u) { i0 += 1; continue; }
          if (((((unsigned)b[((int)i0 + 5) & 15])) % 5u) == 0u) break;
          if (a[(int)i0 & 15] < b[(int)i0 & 15]) h += ((h >> 8)); else last ^= (int)(((unsigned)C[(int)i0 & 31]) & 0xffu);
          i0 += 1;
        }
      }
      h = mix(h, ((unsigned)s->lim));
      if ((((unsigned)s->lim) & 7) == 6) { i1 += 1; continue; }
      if (a[(int)i1 & 15] < b[(int)i1 & 15]) h += ((unsigned)(int)i1); else last ^= (int)(((unsigned)G) & 0xffu);
      i1 += 1;
    }
    h = mix(h, (unsigned)(int)i1);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f1(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { unsigned char i2 = 0;
    while (i2 < (unsigned char)(n)) {
      h ^= (unsigned)touch((int)(((unsigned)s->h * (unsigned)(int)i2) & 0xffu));
      h = mix(h, ((unsigned)b[((int)i2 + 11) & 15]));
      W += (unsigned long long)((unsigned)(int)i2) << 7;
      h = mix(h, ((unsigned)*s->p));
      i2 += 3;
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f2(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { unsigned i1 = (unsigned)(n);
    for (;;) {
      if (!(i1 > 0)) break;
      h = mix(h, ((unsigned)(W >> 12)));
      if (((unsigned)s->h * (unsigned)(int)i1) > 8u) { i1--; continue; }
      switch ((int)i1 & 3) { case 0: h += 5; break; case 1: h ^= ((unsigned)s->lim); break; case 2: last++; break; default: h = mix(h, k); }
      i1--;
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f3(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { int *i0 = a, *e0 = a + (s->lim);
    for (; i0 != e0 && touch((int)(i0 - a) & 7) != 8; i0++) {
      h = mix(h, (unsigned)*i0);
      last = (int)(((h >> 6)) & 0x7fffu);
    }
    h = mix(h, (unsigned)(int)(i0 - a));
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f4(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { int *i0 = a, *e0 = a + ((n & 7));
    for (; i0 != e0; i0++) {
      h = mix(h, (unsigned)*i0);
      if (a[(int)(i0 - a) & 15] < b[(int)(i0 - a) & 15]) h += ((unsigned)C[(int)(i0 - a) & 31]); else last ^= (int)(((unsigned)last) & 0xffu);
      h = mix(h, ((unsigned)*s->p));
    }
    h = mix(h, (unsigned)(int)(i0 - a));
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f5(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { unsigned i0 = (unsigned)(n);
    for (;;) {
      if (!(i0 > 0)) break;
      b[((int)i0 + 6) & 15] = (int)(((unsigned)(int)i0) & 0xffffu);
      h = mix(h, ((unsigned)s->lim));
      h = mix(h, ((unsigned)a[(int)i0 & 15]));
      i0--;
    }
    h = mix(h, (unsigned)(int)i0);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f6(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { long long i2 = (long long)(n);
    for (;;) {
      if (!(i2 > 0)) break;
      last = (int)(((unsigned)a[(int)i2 & 15]) & 0x7fffu);
      i2--;
    }
    h = mix(h, (unsigned)(int)i2);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f7(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { long long i0 = 0;
    for (; i0 < (long long)(s->lim); i0 += 2) {
      if ((((k * 57u + 3u)) % 5u) == 3u) break;
      h ^= (unsigned)touch((int)(((unsigned)(W >> 27)) & 0xffu));
      h ^= (unsigned)touch((int)((k * 10u + 3u) & 0xffu));
      if ((((unsigned)(int)i0) & 7) == 0) h += (k * 10u + 3u); else last ^= (int)((k * 6u + 3u) & 0xffu);
    }
    h = mix(h, (unsigned)(int)i0);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f8(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { unsigned char i0 = 0;
    while (i0 < (unsigned char)(n)) {
      h ^= (unsigned)touch((int)(((unsigned)s->h * (unsigned)(int)i0) & 0xffu));
      h += ((unsigned)G);
      i0 += 1;
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f9(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { unsigned i2 = 0;
    while (i2 < (unsigned)(n) && touch((int)i2 & 7) != 3) {
      h = mix(h, ((unsigned)C[(int)i2 & 31]));
      { int *i1 = a, *e1 = a + (s->lim);
        for (;;) {
          if (!(i1 < e1 && !(((unsigned)*s->p) > 28u))) break;
          h = mix(h, (unsigned)*i1);
          if (((((unsigned)b[((int)(i1 - a) + 10) & 15])) % 5u) == 0u) break;
          i1++;
        }
        h = mix(h, (unsigned)(int)(i1 - a));
      }
      if (((((unsigned)(int)i2)) % 5u) == 0u) h += ((h >> 5)); else last ^= (int)(((unsigned)s->lim) & 0xffu);
      i2 += 3;
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f10(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { int *i0 = a, *e0 = a + ((n & 7));
    while (i0 < e0) {
      h = mix(h, (unsigned)*i0);
      h += (s->mul ^ (unsigned)(int)(i0 - a));
      i0++;
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f11(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { short i2 = 0;
    while (i2 != (short)(n)) {
      h = mix(h, ((unsigned)b[((int)i2 + 6) & 15]));
      i2 += 1;
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f12(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { short i2 = 0;
    for (; i2 < (short)(n); i2 += 1) {
      if (((((h >> 4))) % 5u) == 3u) h += ((unsigned)s->h * (unsigned)(int)i2); else last ^= (int)(((unsigned)(int)i2) & 0xffu);
      last = (int)(((unsigned)b[((int)i2 + 6) & 15]) & 0x7fffu);
      last = (int)(((unsigned)b[((int)i2 + 9) & 15]) & 0x7fffu);
    }
    h = mix(h, (unsigned)(int)i2);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f13(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { unsigned i0 = 0;
    while (i0 < (unsigned)(s->lim)) {
      if (a[(int)i0 & 15] < b[(int)i0 & 15]) break;
      b[((int)i0 + 6) & 15] = (int)(((unsigned)(int)i0) & 0xffffu);
      i0 += 1;
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f14(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { int *i2 = a, *e2 = a + (n);
    while (i2 != e2) {
      h = mix(h, (unsigned)*i2);
      h ^= (unsigned)touch((int)(((unsigned)s->h * (unsigned)(int)(i2 - a)) & 0xffu));
      h = mix(h, ((unsigned)s->h * (unsigned)(int)(i2 - a)));
      if ((((unsigned)last) & 7) == 3) { i2++; continue; }
      *s->p = (int)(((h >> 1)) & 0xffu);
      i2++;
    }
    h = mix(h, (unsigned)(int)(i2 - a));
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f15(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { unsigned char i2 = (unsigned char)(n);
    while (i2 > 0) {
      *s->p = (int)(((unsigned)b[((int)i2 + 10) & 15]) & 0xffu);
      h = mix(h, ((unsigned)G));
      if (((h >> 2)) > 39u) break;
      i2--;
    }
    h = mix(h, (unsigned)(int)i2);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f16(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { short i2 = 0;
    for (;;) {
      if (!(i2 < (short)(n) && !(((k * 62u + 3u) & 7) == 1))) break;
      W += (unsigned long long)((unsigned)C[(int)i2 & 31]) << 7;
      switch ((int)i2 & 3) { case 0: h += 5; break; case 1: h ^= ((unsigned)b[((int)i2 + 13) & 15]); break; case 2: last++; break; default: h = mix(h, k); }
      b[((int)i2 + 1) & 15] = (int)(((unsigned)*s->p) & 0xffffu);
      i2 += 2;
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f17(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { int i0 = 0;
    for (;;) {
      if (!(i0 < (int)((n & 7)) && touch((int)i0 & 7) != 3)) break;
      if (((unsigned)b[((int)i0 + 14) & 15]) > 21u) { i0 += 2; continue; }
      i0 += 2;
    }
    h = mix(h, (unsigned)(int)i0);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f18(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { unsigned char i1 = 0;
    while (i1 < (unsigned char)(1)) {
      if (a[(int)i1 & 15] < b[(int)i1 & 15]) break;
      C[((unsigned)s->h * (unsigned)(int)i1) & 31] = (unsigned char)h;
      h = mix(h, (k * 15u + 3u));
      i1 += 2;
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f19(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { int i0 = (int)(n);
    for (; i0 > 0; i0--) {
      last = (int)(((unsigned)(int)i0) & 0x7fffu);
      h = mix(h, ((unsigned)s->lim));
      h += ((unsigned)s->lim);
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
