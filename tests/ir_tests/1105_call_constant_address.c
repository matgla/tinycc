#include <stdio.h>

typedef int (*fn)(int);

/* A call through a constant address is an absolute address, not a
 * displacement from the call site: it must be materialised in a register
 * and called with BLX (BX for a tail call), never emitted as a PC-relative
 * BL/B.  The calls below are behind a runtime guard (addr == 0) so they
 * are emitted but never executed; on the unfixed compiler the far ones
 * ICE (invalid opcode) and the near one is PC-relative with no relocation. */
__attribute__((noinline)) int call_far(int x, unsigned long addr)
{
  if (addr == 0)
    return ((fn)0x20000100)(x) + 1;
  return x;
}

__attribute__((noinline)) int call_far_odd(int x, unsigned long addr)
{
  if (addr == 0)
    return ((fn)0x20000101)(x) + 1;
  return x;
}

__attribute__((noinline)) int call_near(int x, unsigned long addr)
{
  if (addr == 0)
    return ((fn)0x100)(x) + 1;
  return x;
}

__attribute__((noinline)) int call_far_tail(int x, unsigned long addr)
{
  if (addr == 0)
    return ((fn)0x20000200)(x);
  return x;
}

__attribute__((noinline)) int real_fn(int x) { return x * 2; }

/* Neighbouring cases that are correct even unfixed: an indirect call
 * through a variable function pointer and a direct call. */
__attribute__((noinline)) int call_via_var(int x)
{
  fn f = real_fn;
  return f(x) + 1;
}

int main(void)
{
  printf("%d\n", call_far(3, 5));
  printf("%d\n", call_far_odd(3, 5));
  printf("%d\n", call_near(3, 5));
  printf("%d\n", call_far_tail(3, 5));
  printf("%d\n", call_via_var(3));
  printf("%d\n", real_fn(3));
  return 0;
}
