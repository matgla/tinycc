/* docs/bugs licm-* and redundant-loop-*: a hoist moved a label or skipped an
 * inner preheader; a loop's exit test was taken to hold everywhere in it; and
 * switch-table-phi-copy-lost: a phi copy ran before the dispatch. */
#include <stdio.h>

__attribute__((noinline)) int hoist_label(int a, int b, int n, int c)
{
  static void *const tab[] = { &&A, &&L };
  int s = 0, i = 0, t;
  do {
    i++;
    goto *tab[c];
  A:
    s += 1000;
  L:
    t = a * b;
    s += t; s ^= t + i;
  } while (i < n);
  return s;
}

/* The same, the label named by asm goto. */
__attribute__((noinline)) int hoist_asm_label(int a, int b, int n)
{
  int s = 0, i = 0, t;
  do
  {
    i++;
    asm goto("b %l0" : : : : L);
  L:
    t = a * b;
    s += t;
    s ^= t + i;
  } while (i < n);
  return s;
}

__attribute__((noinline)) unsigned inner_preheader(unsigned a, unsigned b, int n, int m, unsigned c)
{
  unsigned s = 0;
  int j = 10;
  for (int i = 3;; i++, m--) {
    unsigned t = a * b;
    do { unsigned u = i * c; s += u ^ t; s = s * 3 + u; } while (--j > m);
    s ^= t;
    if (i >= n) return s;
  }
}

#define B int b[4]; b[0] = 1; b[1] = 3; b[2] = 4; b[3] = 5;

/* A: the guard is behind another test */
__attribute__((noinline)) int fa(int i, int n, int k, int c)
{
  int s = 0; B
  while (c < n || i < 10) { if (i < 10) s += 1; else s += 100; i++; c++; s += b[0]; }
  return s + b[k & 3];
}
/* B: a jump into the body, past the guard */
__attribute__((noinline)) int fb(int i, int n, int k)
{
  int s = 0; B
  if (n) goto mid;
  while (i < 10) { s += b[0]; mid: if (i < 10) s += 1; else s += 100; i++; }
  return s + b[k & 3];
}
/* C: the compare stands before the guard */
__attribute__((noinline)) int fc(int i, int n, int k)
{
  int s = 0; B
  while (({ if (i >= 10) s += 100; i < 10; })) { i++; s += b[0]; }
  return s + b[k & 3];
}
/* D: the counter is written through its address */
__attribute__((noinline)) void bump4(int *p) { *p += 4; }
__attribute__((noinline)) int fd(int n, int k)
{
  int s = 0, i = k, *p = &i; B
  while (i < 10) { s += b[0]; bump4(p); if (i < 10) s += 1; else s += 100; i++; }
  return s + b[k & 3];
}
/* E: a computed goto takes the new counter back to the compare */
__attribute__((noinline)) int fe(int i, int n, int k)
{
  static void *t[] = {&&top, &&out};
  int s = 0; B
  while (i < 10) { s += b[0]; top: if (i < 10) s += 1; else s += 100; i += 4; goto *t[i > n]; out:; }
  return s + b[k & 3];
}

__attribute__((noinline)) int two_hop(int i, int n)
{
  int b[4];
  b[0] = 1; b[1] = 3; b[2] = 4; b[3] = 5;
  int s = 0;
  int iter = 0;
  while (i < 10)
  {
    s += b[0];
    iter = 0;
  check:
    if (i < 10)
      s += 1;
    else
      s += 100;
    if (iter > 0)
      goto out_inner;
    iter++;
    goto do_inc;
  back:
    goto check;
  do_inc:
    i += 20;
    goto back;
  out_inner:
    if (n > 100)
      break;
  }
  return s + b[n & 3];
}

__attribute__((noinline)) int switch_header(const unsigned char *sel)
{
  int old, i = 0;
  goto H;
D:
  switch (sel[old]) {
  case 0:
  H:
    old = i;
    i = i + 1;
    goto D;
  case 1: return old * 100 + 1;
  case 2: return old * 100 + 2;
  case 3: return old * 100 + 3;
  case 4: return old * 100 + 4;
  case 5: return old * 100 + 5;
  }
  return -old;
}
int main(void)
{
  printf("%d %d %d\n", hoist_label(3, 5, 4, 1), hoist_label(3, 5, 4, 0), hoist_asm_label(3, 5, 4));
  printf("%u\n", inner_preheader(3, 5, 5, 8, 11));
  printf("%d %d %d %d %d\n", fa(7, 6, 1, 0), fb(12, 1, 1), fc(7, 1, 1), fd(1, 7), fe(7, 12, 1));
  printf("%d\n", two_hop(5, 1));
  unsigned char a[] = {0, 0, 0, 1}, b[] = {0, 2}, c[] = {3}, d[] = {0, 0, 9};
  printf("%d ", switch_header(a));
  printf("%d ", switch_header(b));
  printf("%d ", switch_header(c));
  printf("%d ", switch_header(d));
  printf("\n");
  return 0;
}
