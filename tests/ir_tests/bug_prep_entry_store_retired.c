/* Initial values of a local forwarded past a write that the flat entry_store
 * pass did not see.  ssa:slot_const, which took over its work, must not either. */
#include <stdint.h>
#include <stdio.h>

struct S
{
  uint8_t a;
  int8_t sa;
  uint16_t b;
  int16_t sb;
};
struct P
{
  int x, y;
};

/* the constant is wider than the field: a read gives the stored bits only */
__attribute__((noinline)) int narrow_u8(int cond)
{
  struct S s;
  s.a = 0x1234;
  int v = s.a;
  return cond ? v : 0;
}
__attribute__((noinline)) int narrow_s8(int cond)
{
  struct S s;
  s.sa = 0x1284;
  int v = s.sa;
  return cond ? v : 0;
}
__attribute__((noinline)) int narrow_u16(int cond)
{
  struct S s;
  s.b = 0x12345;
  int v = s.b;
  return cond ? v : 0;
}
__attribute__((noinline)) int narrow_s16(int cond)
{
  struct S s;
  s.sb = 0x1abcd;
  int v = s.sb;
  return cond ? v : 0;
}

/* the store after the computed goto runs on one path only */
__attribute__((noinline)) int after_ijmp(int k, int m)
{
  int a[2] = {1, 2};
  static void *t[2];
  t[0] = &&A;
  t[1] = &&B;
  goto *t[k & 1];
A:
  a[0] = 5;
  goto D;
B:;
D:
  if (m)
    k += 3;
  else
    k -= 1;
  return a[0] + k;
}

/* a register output of an asm, written through the member's address */
__attribute__((noinline)) int asm_output(int c)
{
  struct P p = {5, 0};
  __asm__ volatile("" : "=r"(p.y) : "0"(c));
  return p.x + p.y;
}

/* the object's address reaches the call through a chain of 70 copies */
__attribute__((noinline)) void wr(int *p, int a, int b)
{
  p[-1] = a;
  p[1] = b;
}
#define TEN(M, t) M(t##0, t##1) M(t##1, t##2) M(t##2, t##3) M(t##3, t##4) M(t##4, t##5) M(t##5, t##6) M(t##6, t##7) M(t##7, t##8) M(t##8, t##9)
#define DECL(t) int *p##t##0 = 0, *p##t##1 = 0, *p##t##2 = 0, *p##t##3 = 0, *p##t##4 = 0, *p##t##5 = 0, *p##t##6 = 0, *p##t##7 = 0, *p##t##8 = 0, *p##t##9 = 0;
#define CP(a, b) p##a = p##b;
__attribute__((noinline)) int long_chain(int n)
{
  int a[4] = {1, 2, 3, 4};
  DECL(1) DECL(2) DECL(3) DECL(4) DECL(5) DECL(6) DECL(7)
  for (int k = 0; k < n; k++)
  {
    TEN(CP, 1) p19 = p20;
    TEN(CP, 2) p29 = p30;
    TEN(CP, 3) p39 = p40;
    TEN(CP, 4) p49 = p50;
    TEN(CP, 5) p59 = p60;
    TEN(CP, 6) p69 = p70;
    TEN(CP, 7) p79 = &a[1];
  }
  wr(p10, 99, 77);
  return a[0] + a[2];
}

int main(void)
{
  printf("%d %d %d %d\n", narrow_u8(1), narrow_s8(1), narrow_u16(1), narrow_s16(1));
  printf("%d %d\n", after_ijmp(0, 1), after_ijmp(1, 0));
  printf("%d\n", asm_output(3));
  printf("%d\n", long_chain(95));
  return 0;
}
