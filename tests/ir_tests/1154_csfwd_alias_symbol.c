#include <stdio.h>
struct S { int i; int j; };
struct S G = {5, 6};
extern struct S H __attribute__((alias("G")));

/* Report reproducer: write through the alias between copy and read. */
__attribute__((noinline)) int f_alias_write(void) {
  G.i = 5; G.j = 6;
  struct S x;
  int t;
  x = G;
  H.i = 42;
  t = G.i;
  if (x.i != t) return 1;
  return 0;
}

/* Neighbour: write through the alias to a different field; x.i still
 * matches G.i, so the forward (if any) is sound. */
__attribute__((noinline)) int f_alias_other_field(void) {
  G.i = 5; G.j = 6;
  struct S x;
  int t;
  x = G;
  H.j = 42;
  t = G.i;
  if (x.i != t) return 1;
  return 0;
}

/* Neighbour: no intervening write at all. */
__attribute__((noinline)) int f_plain(void) {
  G.i = 5; G.j = 6;
  struct S x;
  int t;
  x = G;
  t = G.i;
  if (x.i != t) return 1;
  return 0;
}

/* Reverse direction: copy from the alias, write through the target. */
__attribute__((noinline)) int f_target_write(void) {
  G.i = 5; G.j = 6;
  struct S x;
  int t;
  x = H;
  G.i = 42;
  t = H.i;
  if (x.i != t) return 1;
  return 0;
}

/* Write through the alias before the copy: the copy sees the new value. */
__attribute__((noinline)) int f_alias_before_copy(void) {
  G.i = 5; G.j = 6;
  struct S x;
  int t;
  H.i = 42;
  x = G;
  t = G.i;
  if (x.i != t) return 1;
  return 0;
}

/* Alias declared before an extern declaration of its target, whose
 * definition follows the function that uses both. */
extern struct S G2;
extern struct S H2 __attribute__((alias("G2")));
__attribute__((noinline)) int f_forward_target(void) {
  struct S x;
  int t;
  G2.i = 5; G2.j = 6;
  x = G2;
  H2.i = 42;
  t = G2.i;
  if (x.i != t) return 1;
  return 0;
}
struct S G2 = {5, 6};

/* Tentative definition of the target: the alias stays pending until the
 * end of the TU, when the function has already been compiled. */
struct S G3;
extern struct S H3 __attribute__((alias("G3")));
__attribute__((noinline)) int f_tentative_target(void) {
  struct S x;
  int t;
  G3.i = 5; G3.j = 6;
  x = G3;
  H3.i = 42;
  t = G3.i;
  if (x.i != t) return 1;
  return 0;
}

/* A call that writes through the alias between copy and read. */
__attribute__((noinline)) void write_alias_i(int v) { H.i = v; }
__attribute__((noinline)) int f_call_alias(void) {
  struct S x;
  int t;
  G.i = 5; G.j = 6;
  x = G;
  write_alias_i(42);
  t = G.i;
  if (x.i != t) return 1;
  return 0;
}

/* Alias declared before the (tentative) definition of its target. */
extern int Arr_alias[4] __attribute__((alias("Arr")));
int Arr[4] = {10, 20, 30, 40};
__attribute__((noinline)) int f_array_alias(void) {
  Arr[1] = 20;
  int x[4];
  int t;
  int k;
  for (k = 0; k < 4; k++) x[k] = Arr[k];
  Arr_alias[1] = 99;
  t = Arr[1];
  if (x[1] != t) return 1;
  return 0;
}

int main(void) {
  printf("%d\n", f_alias_write());
  printf("%d\n", f_alias_other_field());
  printf("%d\n", f_plain());
  printf("%d\n", f_target_write());
  printf("%d\n", f_alias_before_copy());
  printf("%d\n", f_forward_target());
  printf("%d\n", f_tentative_target());
  printf("%d\n", f_call_alias());
  printf("%d\n", f_array_alias());
  return 0;
}
