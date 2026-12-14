// Inline asm memory operands ("m") naming a member of a LOCAL struct or union.
//
// The front end saves such an operand's SValue (a deref of the frame slot the
// member lives in) and emits an ASM_INPUT marker for it.  Propagation rewrites
// the marker to the slot and drops the temporary that held the address, and
// lowering the saved SValue then read through a register nobody set: at -O1 and
// up `ldr r0, [r0, #0]` used the register holding `x` instead of `&p.a`.
// The cases where the operand is a plain scalar local, a local array element, or
// a struct whose address really is taken must stay right.
#include <stdio.h>

#if defined(__arm__)
#define RD(r, m) __asm__("ldr %0, %1" : "=r"(r) : "m"(m))
#else
#define RD(r, m) __asm__("movl %1, %0" : "=r"(r) : "m"(m))
#endif

/* the report's reproducer */
__attribute__((noinline)) int rd_struct_then_use(int x, int y)
{
  struct { int a, b; } p = { x, y };
  int r;
  RD(r, p.a);
  return r + p.a * 2;
}
int main(void){ printf("%d\n", rd_struct_then_use(4, 5)); return 0; }
