/* docs/bugs/asm-input-bitfield-lvalue-read-as-raw-word.md:
 * an "r" asm input that is a bit-field member of a global struct must reach
 * the asm as the field's value, not as the raw 32-bit word holding it.
 * Expected: 9 5 42 / -2 2 / 9 5 / 9
 * Neighbouring shapes that were already right stay in the test so a too-broad
 * fix shows: a local struct's bit-fields, a bit-field through a pointer
 * parameter, a plain global, and a signed bit-field.  Host gcc cannot assemble
 * a narrow bit-field "r" input (it substitutes the 8-bit register half), so
 * the non-ARM branch computes the same values in C. */
#include <stdio.h>

#ifdef __arm__
#define MOV(o, i) __asm__ volatile("mov %0, %1" : "=r"(o) : "r"(i))
#else
#define MOV(o, i) ((o) = (i))
#endif

struct T { unsigned a : 3; unsigned b : 5; };
struct T gt = {5, 9};

struct S { signed char c; signed sb : 3; unsigned b : 4; };
struct S gs = {1, -2, 2};

struct L { unsigned a : 3; unsigned b : 5; };

int gi = 42;

__attribute__((noinline)) void f_global(void)
{
  int x, y, z;
  MOV(x, gt.b);
  MOV(y, gt.a);
  MOV(z, gi);
  printf("%d %d %d\n", x, y, z);
}

__attribute__((noinline)) void f_signed(void)
{
  int x, y;
  MOV(x, gs.sb);
  MOV(y, gs.b);
  printf("%d %d\n", x, y);
}

__attribute__((noinline)) void f_local(void)
{
  struct L lt = {5, 9};
  int x, y;
  MOV(x, lt.b);
  MOV(y, lt.a);
  printf("%d %d\n", x, y);
}

__attribute__((noinline)) void f_ptr(struct T *p)
{
  int x;
  MOV(x, p->b);
  printf("%d\n", x);
}

int main(void)
{
  f_global();
  f_signed();
  f_local();
  struct T local = {5, 9};
  f_ptr(&local);
  return 0;
}