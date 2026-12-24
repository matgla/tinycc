/* docs/bugs/local-addr-cse-narrow-store-value-widened.md
 * A STORE_INDEXED takes its store width from the btype of its value operand.
 * When the value is a non-lvalue SYMREF (an address constant), the address
 * CSE / loop-addr-hoist rewrites must not replace it with a pointer-typed
 * temp: that widens a byte/halfword store to a word store and clobbers the
 * neighbouring bytes. */
#include <stdint.h>
#include <stdio.h>

int g[16];
unsigned char gb[16] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
unsigned short gs[8] = {10, 20, 30, 40, 50, 60, 70, 80};
int gw[8] = {1, 2, 3, 4, 5, 6, 7, 8};

/* v3 of the report: byte store of &g[3], fixed and indexed slot
 * (ssa:local_addr_cse at -O2/-Os) */
__attribute__((noinline)) void st(unsigned k)
{
  gb[1] = (unsigned)(uintptr_t)&g[3];
  gb[k] = (unsigned)(uintptr_t)&g[3];
}

/* v4 of the report: same store in a loop (ssa:loop_addr_hoist at -O1 up) */
__attribute__((noinline)) void loop_st(void)
{
  for (unsigned i = 0; i < 4; i++)
    gb[i] = (unsigned)(uintptr_t)&g[3];
}

/* v1/v2 shape of the report: the address arrives through a const pointer
 * (symref_prop keeps the narrow btype; the hoist rewrites must too) */
static int *const gp = &g[3];
__attribute__((noinline)) void const_st(unsigned k)
{
  gb[2] = (unsigned)(uintptr_t)gp;
  gs[2] = (unsigned)(uintptr_t)gp;
}

/* neighbours the fix must keep: a word store of the same address is a word
 * store (str), and a byte/short store of an ordinary value stays narrow */
__attribute__((noinline)) void word_st(unsigned k)
{
  gw[1] = (unsigned)(uintptr_t)&g[3];
  gw[k] = (unsigned)(uintptr_t)&g[3];
}

__attribute__((noinline)) void val_st(unsigned k, unsigned char c,
                                      unsigned short s)
{
  gb[3] = c;
  gb[k] = c;
  gs[3] = s;
  gs[k] = s;
}

int main(void)
{
  volatile unsigned v = (unsigned)(uintptr_t)&g[3];

  st(5);
  printf("%d %d\n", gb[1] == (unsigned char)v, gb[5] == (unsigned char)v);
  printf("%d %d %d %d %d\n", gb[0], gb[2], gb[4], gb[6], gb[7]);

  /* reset: the loop line below prints cells the loop itself never writes,
     so they must hold their initial values (st(5) left an address byte in
     gb[5], which is host-dependent) */
  gb[0] = 1; gb[1] = 2; gb[2] = 3; gb[3] = 4;
  gb[4] = 5; gb[5] = 6; gb[6] = 7; gb[7] = 8;
  loop_st();
  printf("%d %d %d %d\n", gb[4], gb[5], gb[6], gb[7]);

  const_st(6);
  printf("%d %d %d\n", gb[2] == (unsigned char)v, gs[2] == (unsigned short)v,
         gb[3] == (unsigned char)v);

  word_st(4);
  printf("%d %d\n", gw[1] == (int)v, gw[4] == (int)v);

  val_st(7, 0xA5, 0xB6C7);
  printf("%d %d %d %d\n", gb[3] == 0xA5, gb[7] == 0xA5,
         gs[3] == 0xB6C7, gs[7] == 0xB6C7);
  return 0;
}