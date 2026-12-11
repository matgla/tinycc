/* Report: docs/bugs/addr-taken-param-expr-equal-ignores-store-through-pointer.md
 * Two reads of an address-taken parameter around a store through &p were taken
 * for equal by cmp_expr_fold, folding a != b to 0 at -O1/-O2/-Os.
 */
#include <stdio.h>

/* The report's reproducer, unchanged: store through &p between the reads. */
__attribute__((noinline)) int g(int p, int k){
  int *pp = &p;
  int a = (p ^ k) + 3;
  *pp = k + 1;
  int b = (p ^ k) + 3;
  return a != b;
}

/* Conditional store (the report's a1.c shape): taken for k > 5. */
__attribute__((noinline)) int f(int p, int k){
  int *pp = &p;
  int a = (p ^ k) + 3;
  if (k > 5) *pp = 7;
  int b = (p ^ k) + 3;
  return a != b;
}

/* No store between the reads: the two reads are the same value. */
__attribute__((noinline)) int h(int p, int k){
  int a = (p ^ k) + 3;
  int b = (p ^ k) + 3;
  return a != b;
}

/* Address taken, but no store between the reads. */
__attribute__((noinline)) int at_no_store(int p, int k){
  int *pp = &p;
  int a = (p ^ k) + 3;
  int c = k + 1;
  (void)pp;
  (void)c;
  int b = (p ^ k) + 3;
  return a != b;
}

/* Store through a pointer to another local: p itself does not change. */
__attribute__((noinline)) int other_store(int p, int k){
  int x = 0;
  int *px = &x;
  int a = (p ^ k) + 3;
  *px = k + 1;
  int b = (p ^ k) + 3;
  return a != b;
}

/* Store before both reads: both see the new value. */
__attribute__((noinline)) int pre_store(int p, int k){
  int *pp = &p;
  *pp = k + 1;
  int a = (p ^ k) + 3;
  int b = (p ^ k) + 3;
  return a != b;
}

int main(void){
  printf("%d %d %d %d %d %d\n", g(2, 9), f(2, 9), h(2, 9), at_no_store(2, 9),
         other_store(2, 9), pre_store(2, 9));
  return 0;
}