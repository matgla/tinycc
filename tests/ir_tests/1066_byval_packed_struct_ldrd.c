/* docs/bugs/byval-stack-struct-ldrd-packed-source.md: a by-value struct
 * argument read from a packed member (odd address) was copied with LDRD /
 * LDM / inline word copy because only the struct TYPE's alignment was
 * checked.  Runtime fault (unaligned LDRD) at every -O level.
 *
 * Cases: the report's reproducer (2-word struct on the stack from a packed
 * member), the same shape at 3 words (LDRD pair + trailing word) and at
 * >= 8 words (the large-struct memcpy/inline-copy branch), and the aligned
 * sources of the same three shapes, which must keep working. */
#include <stdio.h>

struct S2 { unsigned long long lo, hi; };
struct S3 { unsigned long long a, b, c; };
struct S9 { unsigned long long a[9]; };

struct __attribute__((packed)) PW2 { char c; struct S2 v; };
struct __attribute__((packed)) PW3 { char c; struct S3 v; };
struct __attribute__((packed)) PW9 { char c; struct S9 v; };

static struct PW2 w2;
static struct PW3 w3;
static struct PW9 w9;
static struct S2 s2;
static struct S3 s3;
static struct S9 s9;

__attribute__((noinline)) unsigned long long take2(int a, int b, int c, int d, struct S2 s)
{ return s.lo + s.hi + a + b + c + d; }

__attribute__((noinline)) unsigned long long take3(int a, int b, int c, int d, struct S3 s)
{ return s.a + s.b + s.c + a + b + c + d; }

__attribute__((noinline)) unsigned long long take9(int a, int b, int c, int d, struct S9 s)
{
  unsigned long long t = 0;
  for (int i = 0; i < 9; i++)
    t += s.a[i];
  return t + a + b + c + d;
}

/* packed members: the source address is odd */
__attribute__((noinline)) unsigned long long g2(struct PW2 *p) { return take2(0, 0, 0, 0, p->v); }
__attribute__((noinline)) unsigned long long g3(struct PW3 *p) { return take3(0, 0, 0, 0, p->v); }
__attribute__((noinline)) unsigned long long g9(struct PW9 *p) { return take9(0, 0, 0, 0, p->v); }

/* aligned sources: the same shapes through a word-aligned pointer */
__attribute__((noinline)) unsigned long long h2(struct S2 *p) { return take2(1, 2, 3, 4, *p); }
__attribute__((noinline)) unsigned long long h3(struct S3 *p) { return take3(1, 2, 3, 4, *p); }
__attribute__((noinline)) unsigned long long h9(struct S9 *p) { return take9(1, 2, 3, 4, *p); }

int main(void)
{
  w2.v.lo = 0x123456789abcdef1ULL;
  w2.v.hi = 3;
  w3.v.a = 11;
  w3.v.b = 22;
  w3.v.c = 33;
  for (int i = 0; i < 9; i++)
    w9.v.a[i] = 100ULL * (i + 1);
  s2.lo = 7;
  s2.hi = 9;
  s3.a = 5;
  s3.b = 6;
  s3.c = 8;
  for (int i = 0; i < 9; i++)
    s9.a[i] = 1000ULL * (i + 1);

  printf("%llx\n", g2(&w2));
  printf("%llx\n", g3(&w3));
  printf("%llx\n", g9(&w9));
  printf("%llx\n", h2(&s2));
  printf("%llx\n", h3(&s3));
  printf("%llx\n", h9(&s9));
  return 0;
}
