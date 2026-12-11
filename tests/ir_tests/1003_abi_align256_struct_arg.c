/* docs/bugs/abi-argument-alignment-256-truncated-to-zero.md:
 * TCCAbiArgDesc.alignment is uint8_t, so an argument type aligned to 256 or
 * more truncates to 0 and the AAPCS 8-byte alignment rules (even-register
 * rule, NSAA rounded to 8) are not applied.  The callee's va_arg rounds the
 * vararg pointer to the type's full alignment while the caller never reserves
 * past the AAPCS cap of 8, so the two disagree for every alignment above 8.
 * Reproducer A is the report's unchanged; B/k2 are the neighbours that must
 * stay correct; M16/M64 are the alignments 9..255, which fit the descriptor
 * field and so sat outside the report's reproducer but break the same way. */
#include <stdio.h>
#include <stdarg.h>

struct A { _Alignas(256) int x; };

__attribute__((noinline)) void v(int n, ...)
{
  va_list ap;
  va_start(ap, n);
  struct A a = va_arg(ap, struct A);
  int k = va_arg(ap, int);
  printf("%d %d %d\n", n, a.x, k);
  va_end(ap);
}

__attribute__((noinline)) void g(int x)
{
  struct A a = {x};
  v(1, a, x + 1);
}

/* Neighbour: an 8-aligned struct arg is handled correctly today (alignment 8
 * fits in the descriptor field); the fix must not change it. */
struct B { _Alignas(8) int y; };

__attribute__((noinline)) void v8(int n, ...)
{
  va_list ap;
  va_start(ap, n);
  struct B b = va_arg(ap, struct B);
  int k = va_arg(ap, int);
  printf("%d %d %d\n", n, b.y, k);
  va_end(ap);
}

/* Neighbour: the named-call shape the report notes is hit too (the struct
 * argument of an alignment >= 8 must keep the even-register / 8-aligned
 * stack-slot rule on both the call and the parameter side). */
__attribute__((noinline)) void k2(int n, struct A a, int k)
{
  printf("%d %d %d\n", n, a.x, k);
}

/* The alignments 9..255: the descriptor field holds them, so the caller
 * placed them as the type asked while va_arg rounded the vararg pointer to
 * the same value; AAPCS places an argument at 8-aligned stack bytes, so both
 * sides are wrong and the read lands past the bytes the caller wrote. */
struct C16 { _Alignas(16) int y; };
struct C64 { _Alignas(64) int y; };

__attribute__((noinline)) void vmid(int n, ...)
{
  va_list ap;
  va_start(ap, n);
  struct C16 c16 = va_arg(ap, struct C16);
  int k1 = va_arg(ap, int);
  struct C64 c64 = va_arg(ap, struct C64);
  int k2 = va_arg(ap, int);
  printf("%d %d %d %d %d\n", n, c16.y, k1, c64.y, k2);
  va_end(ap);
}

__attribute__((noinline)) void kmid(int n, struct C16 c16, struct C64 c64, int k)
{
  printf("%d %d %d %d\n", n, c16.y, c64.y, k);
}

int main(void)
{
  g(5);
  struct B b = {7};
  v8(2, b, 8);
  struct A a = {9};
  k2(3, a, 4);
  struct C16 c16 = {11};
  struct C64 c64 = {13};
  vmid(4, c16, 12, c64, 14);
  kmid(5, c16, c64, 15);
  return 0;
}
