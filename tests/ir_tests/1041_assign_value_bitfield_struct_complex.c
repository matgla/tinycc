#include <stdio.h>

struct B {
  unsigned f : 5;
  unsigned g : 3;
};

struct S {
  int x;
  int y;
};

struct __attribute__((packed)) P9 {
  int a;
  int b;
  unsigned char c;
};

static struct B gb;
static volatile struct B vgb;
static struct S gs, gt = {1, 2};
static volatile struct S vgs;
static struct P9 gp = {0, 0, 0}, gq = {10, 20, 3};
static _Complex int gz;
static _Complex float gf;
static _Complex double gd;

__attribute__((noinline)) static int bb(void)
{
  gb.f = 19;
  vgb.f = 19;
  return 100;
}

__attribute__((noinline)) static int bb_loc(struct B *p)
{
  p->f = 17;
  return 100;
}

__attribute__((noinline)) static int bs(void)
{
  gs.x = 99;
  vgs.x = 99;
  return 100;
}

__attribute__((noinline)) static int bs_loc(struct S *p)
{
  p->x = 99;
  return 100;
}

__attribute__((noinline)) static int bp9(void)
{
  gp.a = 999;
  gp.c = 99;
  return 100;
}

__attribute__((noinline)) static int bz(void)
{
  __real__ gz = 99;
  return 100;
}

__attribute__((noinline)) static int bz_loc(_Complex int *p)
{
  __real__ *p = 99;
  return 100;
}

__attribute__((noinline)) static float bf(void)
{
  __real__ gf = 99.0f;
  return 100.0f;
}

__attribute__((noinline)) static double bd(void)
{
  __real__ gd = 99.0;
  return 100.0;
}

__attribute__((noinline)) static int test_bitfields(int n)
{
  struct B lb = {0, 0};
  struct B *lp = &lb;
  int r1 = (gb.f = n) + bb();
  int r2 = (vgb.f = n) + bb();
  int r3 = (lp->f = n) + bb_loc(&lb);
  return r1 * 1000000 + r2 * 1000 + r3;
}

__attribute__((noinline)) static int test_structs(void)
{
  struct S ls = {0, 0};
  struct S *sp = &ls;
  int r1 = (gs = gt).x + bs();
  int r2 = (*sp = gt).x + bs_loc(&ls);
  int r3 = (vgs = gt).x + bs();
  int r4 = (gp = gq).a + bp9();
  return r1 + r2 * 1000 + r3 + r4;
}

__attribute__((noinline)) static void test_complex(void)
{
  _Complex int c = 1 + 2i;
  _Complex int lz = 0;
  _Complex int *zp = &lz;
  _Complex float cf = 1.0f + 2.0fi;
  _Complex double cd = 3.0 + 4.0i;

  printf("cz: %d\n", __real__ (gz = c) + bz());
  printf("cl: %d\n", __real__ (*zp = c) + bz_loc(&lz));
  printf("ci: %d\n", __real__ (gz = 1 + 2i) + bz());
  printf("cf: %d\n", (int)(__real__ (gf = cf) + bf()));
  printf("cd: %d\n", (int)(__real__ (gd = cd) + bd()));
}

int main(void)
{
  printf("bf: %d\n", test_bitfields(1));
  printf("st: %d\n", test_structs());
  test_complex();
  return 0;
}
