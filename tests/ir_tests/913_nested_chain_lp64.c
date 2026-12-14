/* Nested functions on LP64: an 8-byte chain slot (frame and .data), captures
 * read/written through 1-3 levels, sibling calls passing the caller's own
 * chain, nested functions through pointers (trampolines: apply, qsort),
 * recursion, struct/double captures.  apply's function pointer parameter
 * was a 4-byte FUNC vreg on x86_64 (a truncated indirect call). */
#include <stdio.h>
#include <stdlib.h>
struct P { int x, y; double w; };
__attribute__((noinline)) int apply(int (*f)(int), int v) { return f(v) + f(v + 1); }
__attribute__((noinline)) long outer(int base, long scale) {
  int count = 0;
  long acc = 0;
  char tag = 'q';
  struct P pt = {3, 4, 1.5};
  double d = 0.25;
  int add(int v) { count++; return v + base; }
  long mul(long v) { count += 2; return v * scale + add((int)v); }
  void bump(void) {
    int inner = 7;
    void deep(void) { acc += inner + base; count += 10; pt.x++; }   /* 2 levels */
    deep();
    acc += mul(inner);
  }
  int rec(int n) { return n <= 0 ? base : n + rec(n - 1); }
  double fp(double a, int k) { return a * d + pt.w * k + pt.y; }
  bump();
  bump();
  acc += add(5) + mul(3) + rec(4);
  acc += apply(add, 10);                       /* trampoline */
  acc += (long)(fp(2.0, 3) * 100);
  acc += tag;
  printf("count=%d pt.x=%d acc=%ld\n", count, pt.x, acc);
  return acc;
}
__attribute__((noinline)) void sorted(int *a, int n, int desc) {
  int calls = 0;
  int cmp(const void *x, const void *y) {
    calls++;
    int u = *(const int *)x, v = *(const int *)y;
    return desc ? (v > u) - (v < u) : (u > v) - (u < v);
  }
  qsort(a, n, sizeof *a, cmp);
  for (int i = 0; i < n; i++) printf("%d ", a[i]);
  printf("(%s)\n", calls > 0 ? "called" : "not called");
}
int three(int a) {
  int l1(int b) {
    int l2(int c) {
      int l3(int e) { return a * 1000 + b * 100 + c * 10 + e; }
      return l3(c + 1);
    }
    return l2(b + 1);
  }
  return l1(a + 1);
}
int main(void) {
  printf("%ld\n", outer(5, 3));
  printf("%ld\n", outer(-2, 7));
  int a[] = {5, 2, 9, 1, 7, 3};
  sorted(a, 6, 0);
  sorted(a, 6, 1);
  printf("%d\n", three(1));
  return 0;
}
