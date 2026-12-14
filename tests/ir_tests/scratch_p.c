#include <stdio.h>

/* A: const-initialised member (a folded value is not an address) */
__attribute__((noinline)) int a(void)
{
  struct { int a, b; } p = { 1, 2 };
  int r;
  asm("ldr %0, %1" : "=r"(r) : "m"(p.b));
  return r;
}

/* B: member written through a pointer, then read by asm */
__attribute__((noinline)) int b(int x)
{
  struct { int a, b; } p = { 1, 2 };
  int *q = &p.b;
  *q = x;
  int r;
  asm("ldr %0, %1" : "=r"(r) : "m"(p.b));
  return r + p.a;
}

/* C: the operand is a deref of a pointer to a member */
__attribute__((noinline)) int c(int x)
{
  struct { int a, b; } p = { 1, 2 };
  int *q = &p.b;
  *q = x;
  int r;
  asm("ldr %0, %1" : "=r"(r) : "m"(*q));
  return r;
}

/* D: 64-bit member, low word read */
__attribute__((noinline)) int d(long long x)
{
  struct { long long q; } u = { x };
  int lo;
  asm("ldr %0, %1" : "=r"(lo) : "m"(u.q));
  return lo;
}

/* E: member of a struct that is also read by C after the asm */
__attribute__((noinline)) int e(int x, int y)
{
  struct { int a, b; } p = { x, y };
  int r;
  asm("ldr %0, %1" : "=r"(r) : "m"(p.b));
  return r + p.a + p.b;
}

/* F: union member, second member */
__attribute__((noinline)) int f(int x)
{
  union { int a, b; } u;
  u.b = x;
  int r;
  asm("ldr %0, %1" : "=r"(r) : "m"(u.b));
  return r;
}

/* G: member of a by-value struct parameter */
struct s { int a, b; };
__attribute__((noinline)) int g(struct s p)
{
  int r;
  asm("ldr %0, %1" : "=r"(r) : "m"(p.b));
  return r;
}

/* H: nested struct member */
__attribute__((noinline)) int h(int x, int y)
{
  struct outer { int z; struct { int a, b; } in; } p = { x, { y, y + 1 } };
  int r;
  asm("ldr %0, %1" : "=r"(r) : "m"(p.in.b));
  return r;
}

int main(void)
{
  printf("a=%d\n", a());
  printf("b=%d\n", b(7));
  printf("c=%d\n", c(9));
  printf("d=%d\n", d(0x1122334455667788LL));
  printf("e=%d\n", e(3, 4));
  printf("f=%d\n", f(11));
  printf("g=%d\n", g((struct s){ 1, 6 }));
  printf("h=%d\n", h(1, 5));
  return 0;
}
