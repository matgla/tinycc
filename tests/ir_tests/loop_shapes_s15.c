/* generated: gen_loop_shapes.py 15 20 */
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
  { int i0 = (int)(n);
    for (;;) {
      if (!(i0 > 0 && touch((int)i0 & 7) != 4)) break;
      h ^= (unsigned)touch((int)(((unsigned)G) & 0xffu));
      h ^= (unsigned)touch((int)((s->mul ^ (unsigned)(int)i0) & 0xffu));
      i0--;
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f1(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { unsigned char i0 = 0;
    if (i0 < (unsigned char)(n)) do {
      h = mix(h, ((unsigned)G));
      h = mix(h, ((h >> 3)));
      if ((((unsigned)last) & 7) == 1) break;
      i0 += 1;
    } while (i0 < (unsigned char)(n));
    h = mix(h, (unsigned)(int)i0);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f2(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { long long i0 = 0;
    if (i0 < (long long)(n)) do {
      G = (int)(((unsigned)C[(int)i0 & 31]) & 0xffu);
      last = (int)(((unsigned)*s->p) & 0x7fffu);
      h = mix(h, ((unsigned)(int)i0));
      h = mix(h, ((unsigned)b[((int)i0 + 3) & 15]));
      i0 += 3;
    } while (i0 < (long long)(n));
    h = mix(h, (unsigned)(int)i0);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f3(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { short i1 = 0;
    for (;;) {
      if (!(i1 < (short)(s->lim) && touch((int)i1 & 7) != 8)) break;
      switch ((int)i1 & 3) { case 0: h += 5; break; case 1: h ^= ((unsigned)s->lim); break; case 2: last++; break; default: h = mix(h, k); }
      last = (int)(((unsigned)(int)i1) & 0x7fffu);
      i1 += 3;
    }
    h = mix(h, (unsigned)(int)i1);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f4(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { long long i2 = 0;
    for (;;) {
      if (!(i2 != (long long)(n))) break;
      if ((((unsigned)a[(int)i2 & 15]) & 7) == 6) break;
      h ^= (unsigned)touch((int)(((unsigned)G) & 0xffu));
      if ((((k * 69u + 3u)) % 5u) == 1u) break;
      if (((unsigned)a[(int)i2 & 15]) > 19u) h += ((unsigned)G); else last ^= (int)((s->mul ^ (unsigned)(int)i2) & 0xffu);
      i2 += 1;
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f5(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { long long i0 = 0;
    if (i0 < (long long)(5)) do {
      h += ((unsigned)b[((int)i0 + 7) & 15]);
      h += ((h >> 3));
      if (a[(int)i0 & 15] < b[(int)i0 & 15]) h += ((h >> 7)); else last ^= (int)(((h >> 8)) & 0xffu);
      i0 += 2;
    } while (i0 < (long long)(5) && touch((int)i0 & 7) != 2);
    h = mix(h, (unsigned)(int)i0);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f6(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { int i2 = (int)(3);
    for (; i2 > 0 && !((((unsigned)C[(int)i2 & 31]) & 7) == 6); i2--) {
      h = mix(h, ((h >> 4)));
      h = mix(h, ((unsigned)*s->p));
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f7(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { int i1 = 0;
    for (;;) {
      if (!(i1 < (int)((n & 7)) && touch((int)i1 & 7) != 0)) break;
      h = mix(h, ((unsigned)s->lim));
      last = (int)(((unsigned)s->lim) & 0x7fffu);
      if ((((unsigned)last) & 7) == 0) { i1 += 1; continue; }
      i1 += 1;
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f8(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { int i1 = 0;
    for (; i1 != (int)(s->lim); i1 += 1) {
      last = (int)((s->mul ^ (unsigned)(int)i1) & 0x7fffu);
      C[((unsigned)b[((int)i1 + 0) & 15]) & 31] = (unsigned char)h;
      h = mix(h, ((unsigned)C[(int)i1 & 31]));
      if (((unsigned)G) > 18u) continue;
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f9(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { short i0 = 0;
    if (i0 < (short)(n)) do {
      if ((((unsigned)(W >> 11)) & 7) == 2) h += ((unsigned)last); else last ^= (int)(((unsigned)C[(int)i0 & 31]) & 0xffu);
      h += ((unsigned)s->h * (unsigned)(int)i0);
      i0 += 3;
    } while (i0 < (short)(n));
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f10(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { int i2 = 0;
    while (i2 < (int)(n)) {
      if (a[(int)i2 & 15] < b[(int)i2 & 15]) h += ((unsigned)C[(int)i2 & 31]); else last ^= (int)(((unsigned)*s->p) & 0xffu);
      i2 += 3;
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f11(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { unsigned char i2 = (unsigned char)(8);
    while (i2 > 0) {
      if (a[(int)i2 & 15] < b[(int)i2 & 15]) { i2--; continue; }
      i2--;
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f12(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { int i1 = (int)((n & 7));
    for (; i1 > 0; i1--) {
      if ((((unsigned)(int)i1) & 7) == 7) continue;
    }
    h = mix(h, (unsigned)(int)i1);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f13(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { long long i1 = (long long)(s->lim);
    while (i1 > 0 && touch((int)i1 & 7) != 3) {
      last = (int)(((unsigned)G) & 0x7fffu);
      W += (unsigned long long)((unsigned)a[(int)i1 & 15]) << 7;
      if (((((unsigned)s->lim)) % 5u) == 0u) { i1--; continue; }
      i1--;
    }
    h = mix(h, (unsigned)(int)i1);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f14(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { int *i2 = a, *e2 = a + (n);
    while (i2 != e2) {
      h = mix(h, (unsigned)*i2);
      h += ((unsigned)b[((int)(i2 - a) + 1) & 15]);
      h = mix(h, ((unsigned)(W >> 33)));
      h += ((unsigned)G);
      *s->p = (int)(((unsigned)(int)(i2 - a)) & 0xffu);
      i2++;
    }
    h = mix(h, (unsigned)(int)(i2 - a));
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f15(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { long long i1 = (long long)((n & 7));
    for (;;) {
      if (!(i1 > 0)) break;
      *s->p = (int)(((unsigned)b[((int)i1 + 6) & 15]) & 0xffu);
      last = (int)(((unsigned)G) & 0x7fffu);
      *s->p = (int)(((unsigned)a[(int)i1 & 15]) & 0xffu);
      if (((((unsigned)s->lim)) % 5u) == 4u) break;
      i1--;
    }
    h = mix(h, (unsigned)(int)i1);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f16(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { int *i0 = a, *e0 = a + (n);
    if (i0 != e0) do {
      h = mix(h, (unsigned)*i0);
      G = (int)(((unsigned)last) & 0xffu);
      i0++;
    } while (i0 != e0);
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f17(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { unsigned char i0 = 0;
    for (; i0 < (unsigned char)(s->lim); i0 += 3) {
      W += (unsigned long long)((unsigned)b[((int)i0 + 4) & 15]) << 7;
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f18(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { int *i1 = a, *e1 = a + (n);
    for (;;) {
      if (!(i1 != e1 && !(((unsigned)last) > 34u))) break;
      h = mix(h, (unsigned)*i1);
      h = mix(h, ((unsigned)C[(int)(i1 - a) & 31]));
      last = (int)(((unsigned)b[((int)(i1 - a) + 13) & 15]) & 0x7fffu);
      h += ((unsigned)(W >> 3));
      switch ((int)(i1 - a) & 3) { case 0: h += 5; break; case 1: h ^= ((unsigned)*s->p); break; case 2: last++; break; default: h = mix(h, k); }
      i1++;
    }
  }
  return mix(h, (unsigned)last);
}
__attribute__((noinline)) unsigned f19(int *a, int *b, struct S *s, int n, unsigned k)
{
  unsigned h = k; int last = -1;
  { short i0 = 0;
    for (;;) {
      if (!(i0 != (short)(n))) break;
      if (a[(int)i0 & 15] < b[(int)i0 & 15]) { i0 += 1; continue; }
      h += ((unsigned)s->lim);
      i0 += 1;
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
