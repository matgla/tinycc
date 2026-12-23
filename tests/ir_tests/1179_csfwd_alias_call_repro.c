#include <stdio.h>
struct S { int i; int j; };
struct S G = {5, 6};
extern struct S H __attribute__((alias("G")));
extern struct S I __attribute__((alias("H")));

/* Exact report reproducer: the call writes G.i through its alias H. */
static __attribute__((noinline)) void setit(void) { H.i = 42; }
__attribute__((noinline)) int f(void) {
  struct S x;
  int u;
  x = G;
  setit();
  u = G.i;
  if (x.i != u) return 1;
  return 0;
}

/* Reverse direction: copy from H, then write G.i through the target. */
static __attribute__((noinline)) void set_target(void) { G.i = 42; }
__attribute__((noinline)) int f_reverse(void) {
  struct S x;
  int u;
  G.i = 5; G.j = 6;
  x = H;
  set_target();
  u = H.i;
  if (x.i != u) return 1;
  return 0;
}

/* A second alias in the chain must canonicalize to the same object too. */
static __attribute__((noinline)) void setit_chain(void) { I.i = 42; }
__attribute__((noinline)) int f_alias_chain(void) {
  struct S x;
  int u;
  G.i = 5; G.j = 6;
  x = G;
  setit_chain();
  u = G.i;
  if (x.i != u) return 1;
  return 0;
}

/* Writing another field does not change the copied field. */
static __attribute__((noinline)) void setit_other_field(void) { H.j = 42; }
__attribute__((noinline)) int f_other_field(void) {
  struct S x;
  int u;
  G.i = 5; G.j = 6;
  x = G;
  setit_other_field();
  u = G.i;
  if (x.i != u) return 1;
  return 0;
}

/* A write before the copy is visible in the copy. */
__attribute__((noinline)) int f_before_copy(void) {
  struct S x;
  int u;
  G.i = 5; G.j = 6;
  setit();
  x = G;
  u = G.i;
  if (x.i != u) return 1;
  return 0;
}

int main(void) {
  printf("%d\n", f());
  printf("%d\n", f_reverse());
  printf("%d\n", f_alias_chain());
  printf("%d\n", f_other_field());
  printf("%d\n", f_before_copy());
  return 0;
}
