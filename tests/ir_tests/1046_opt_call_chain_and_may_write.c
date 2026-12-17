#include <stdio.h>
#include <stddef.h>
#include <string.h>

__attribute__((noinline)) int ccr_src(int x)
{
  return x * 7;
}

static int *ccr_gp;
static int ccr_seen[4];
static int ccr_n;

__attribute__((noinline)) void ccr_use(int x)
{
  ccr_seen[ccr_n++] = x;
  ccr_seen[ccr_n++] = *ccr_gp;
}

__attribute__((noinline)) int ccr_addr(int a)
{
  int v = 1;
  int *pv = &v;
  ccr_gp = pv;
  v = ccr_src(a);
  ccr_use(v);
  v = ccr_src(a + 1);
  ccr_use(v);
  return v;
}

static int ag_acc;
static int ag_one = 1;
__attribute__((noinline)) int ag_f1(int x)
{
  ag_acc += 1;
  return x * 3 + 1;
}
__attribute__((noinline)) void ag_g1(int x)
{
  ag_acc += x;
}

__attribute__((noinline)) int ccr_asm_goto(int a, int b, int c)
{
  int y = ag_f1(a);
  ag_g1(y);
#if defined(__TINYC__) || defined(__arm__)
  asm goto("cmp %0, #0\n\tbeq %l1" : : "r"(c) : "cc" : L1);
#else
  asm goto("testl %0, %0\n\tje %l1" : : "r"(c) : "cc" : L1);
#endif
  y = ag_f1(b);
  return y;
L1:
  return y + 100;
}

struct CmS
{
  int a[16];
};
static struct CmS cm_g = {{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16}};

__attribute__((noinline)) int cm_diamond(int cond, int val)
{
  struct CmS x;
  struct CmS local_s = {{0}};
  x = cm_g;
  memset(cond ? &local_s : &cm_g, val, sizeof(cm_g));
  int u = cm_g.a[0];
  if (x.a[0] != u)
    return 1 + local_s.a[0];
  return 0;
}

int main(void)
{
  int r = ccr_addr(2);
  printf("%d %d %d %d %d\n", ccr_seen[0], ccr_seen[1], ccr_seen[2], ccr_seen[3], r);
  printf("%d %d %d\n", ccr_asm_goto(2, 5, ag_one), ccr_asm_goto(2, 5, ag_one - 1), ag_acc);
  printf("%d\n", cm_diamond(0, 0x2a));
  return 0;
}
