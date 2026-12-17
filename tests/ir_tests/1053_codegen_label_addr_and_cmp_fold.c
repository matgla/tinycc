#include <stdio.h>

/* 1. codegen-drops-reload-at-address-taken-label */
static __attribute__((noinline)) int test_label_addr_reload(int n, int m) {
  int s = 0, i = 0;
  void *t = m ? &&latch : &&top;
  goto *t;
top:
  for (i = 0; i < n; i++) {
    s += 10;
  latch:
    s++;
  }
  return s;
}

static __attribute__((noinline)) int test_label_addr_backward(int n) {
  int s = 1;
back_target:
  s += 2;
  void *p = &&back_target;
  if (s < n)
    goto *p;
  return s;
}

/* 2. cmp-offset-fold-ignores-barrel-shift */
static __attribute__((noinline)) int test_cmp_barrel_shift(int x) {
  int t = x + 4;
  int u = x - 2;
  return (t > (x << 1)) * 10 + (u == (x >> 1));
}

/* 3. cmp-offset-fold-keeps-unreachable-phi-operands */
#ifdef __TINYC__
#pragma comment(option, "-fno-vrp")
#endif
static __attribute__((noinline)) int test_cmp_phi_prune(int x, int c, int d) {
  int t = x + 1;
  int r = c;
  if (t < x)
    r = d;
  return r * 3;
}

/* 4. cmp-offset-fold-param-written-by-nested-function */
static __attribute__((noinline)) int test_nested_cmp(int p, int v) {
  void set(int x) { p = x; }
  int t1 = p + 2;
  set(v);
  int t2 = p + 1;
  return t1 < t2;
}

static __attribute__((noinline)) int test_nested_cmp_direct(int p, int v) {
  void set(int x) { p = x; }
  int t1 = p + 1;
  set(v);
  return t1 < p;
}

/* 5. cmp-stack-addr-fold-ignores-address-taken-var */
static __attribute__((noinline)) void set_ptr(int **pp, int *q) { *pp = q; }

static __attribute__((noinline)) int test_stack_addr_addrtaken(int *q) {
  int x[2] = {0, 0};
  int *p = x;
  set_ptr(&p, q);
  if (p == x)
    return 1 + x[1];
  return 2;
}

int main(void) {
  int y[2] = {0, 0};
  printf("lbl=%d %d %d\n",
         test_label_addr_reload(3, 0),
         test_label_addr_reload(3, 1),
         test_label_addr_backward(6));
  printf("sh=%d\n", test_cmp_barrel_shift(5));
  printf("phi=%d\n", test_cmp_phi_prune(1, 2, 9));
  printf("nest=%d %d\n", test_nested_cmp(1, 100), test_nested_cmp_direct(1, 100));
  printf("sav=%d\n", test_stack_addr_addrtaken(y));
  return 0;
}
