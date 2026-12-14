// Inline asm memory operands ("m") naming a member of a LOCAL struct or union.
//
// The front end saves such an operand's SValue (a deref of the frame slot the
// member lives in) and emits an ASM_INPUT marker for it.  Propagation rewrites
// the marker and drops the temporary that held the member's address, and
// lowering the saved SValue then read through a register nobody set: at -O1 and
// up `ldr r0, [r0, #0]` used the register holding `x` instead of `&p.a`.
// Second member, both members at once, a member at a displacement, the low word
// of a 64-bit member, a member of a union, of a struct passed by value, or read
// through a pointer to the member: all read the member now.  The cases where the
// operand already names its object directly -- a plain scalar local, a local
// array element -- and the "+m" form must stay right.
#include <stdio.h>

#if defined(__arm__)
#define RD(r, m) __asm__("ldr %0, %1" : "=r"(r) : "m"(m))
#else
#define RD(r, m) __asm__("movl %1, %0" : "=r"(r) : "m"(m))
#endif

/* the report's reproducer */
__attribute__((noinline)) int rd_struct_a(int x, int y)
{
  struct { int a, b; } p = { x, y };
  int r;
  RD(r, p.a);
  return r;
}

/* the second member of the same local struct */
__attribute__((noinline)) int rd_struct_b(int x, int y)
{
  struct { int a, b; } p = { x, y };
  int r;
  RD(r, p.b);
  return r;
}

/* both members of one local struct, in one asm statement */
__attribute__((noinline)) int rd_struct_both(int x, int y)
{
  struct { int a, b; } p = { x, y };
  int r, s;
#if defined(__arm__)
  __asm__("ldr %0, %2\n\tldr %1, %3" : "=r"(r), "=r"(s) : "m"(p.a), "m"(p.b));
#else
  __asm__("movl %2, %0\n\tmovl %3, %1" : "=r"(r), "=r"(s) : "m"(p.a), "m"(p.b));
#endif
  return r * 3 + s;
}

/* a member at an offset that needs an address with a displacement */
__attribute__((noinline)) int rd_struct_c(int x, int y, int z, int w)
{
  struct { int a, b, c, d; } p = { x, y, z, w };
  int r;
  RD(r, p.c);
  return r;
}

/* a wider operand: the low word of a 64-bit member of a local struct */
__attribute__((noinline)) int rd_wider_member(long long x)
{
  struct { long long q; } u = { x };
  int lo;
  RD(lo, u.q);
  return lo;
}

/* a member of a local union */
__attribute__((noinline)) int rd_union_member(int x)
{
  union { struct { int lo, hi; } s; int v[2]; } u;
  u.v[0] = x;
  u.v[1] = x + 1;
  int r;
  RD(r, u.s.hi);
  return r;
}

/* a local array element, with the struct in front of it */
__attribute__((noinline)) int rd_struct_and_array(int x, int y)
{
  struct { int a, b; } p = { x, y };
  int buf[2];
  buf[0] = x - 1;
  int r;
  RD(r, p.b);
  return r + buf[0];
}

/* an "m" input of a struct member read through a pointer (address really taken) */
__attribute__((noinline)) int rd_struct_through_pointer(int x, int y)
{
  struct { int a, b; } p = { x, y };
  int *pa = &p.a;
  int r;
  RD(r, *pa);
  return r + p.b;
}

/* the same, with the member written through that pointer first: the marker ends
 * up naming an address the propagation passes made from the pointer's own vreg */
__attribute__((noinline)) int rd_written_member_through_pointer(int x)
{
  struct { int a, b; } p = { 1, 2 };
  int *q = &p.b;
  *q = x;
  int r;
  RD(r, *q);
  return r;
}

/* a member of a struct passed by value */
struct pair { int a, b; };
__attribute__((noinline)) int rd_struct_param(int x, int y)
{
  struct pair p = { x, y };
  int r;
  RD(r, p.b);
  return r;
}

/* a member of a struct with a constant initialiser: the value the passes know is
 * not the address the operand needs */
__attribute__((noinline)) int rd_struct_const_init(void)
{
  struct { int a, b; } p = { 1, 2 };
  int r;
  RD(r, p.b);
  return r;
}

/* "+m" on a member of a local struct */
__attribute__((noinline)) int rw_struct_a(int x, int y)
{
  struct { int a, b; } p = { x, y };
#if defined(__arm__)
  asm volatile("ldr r0, %0\n\tadds r0, r0, #5\n\tstr r0, %0" : "+m"(p.a) : : "r0");
#else
  asm volatile("movl %0, %%eax\n\taddl $5, %%eax\n\tmovl %%eax, %0" : "+m"(p.a) : : "eax");
#endif
  return p.a + p.b;
}

/* correct cases the fix must keep: a plain scalar local ... */
__attribute__((noinline)) int rd_scalar_local(int x)
{
  int q = x * 2;
  int r;
  RD(r, q);
  return r;
}

/* ... a scalar holding a computed value ... */
__attribute__((noinline)) int rd_scalar_computed(int x, int y)
{
  int q;
  q = x * 3 + y;
  int r;
  RD(r, q);
  return r;
}

/* ... a local array element ... */
__attribute__((noinline)) int rd_local_array_element(int x)
{
  int buf[3];
  buf[2] = x + 4;
  int r;
  RD(r, buf[2]);
  return r;
}

/* ... a member of a local struct that is read by C afterwards too ... */
__attribute__((noinline)) int rd_struct_then_use(int x, int y)
{
  struct { int a, b; } p = { x, y };
  int r;
  RD(r, p.a);
  return r + p.a * 2;
}

int main(void)
{
  printf("a=%d b=%d both=%d c=%d wide=%d\n", rd_struct_a(3, 4), rd_struct_b(3, 4), rd_struct_both(5, 6),
         rd_struct_c(1, 2, 30, 4), rd_wider_member(0x1122334455667788LL));
  printf("union=%d array=%d ptr=%d written=%d param=%d const=%d\n", rd_union_member(11), rd_struct_and_array(8, 9),
         rd_struct_through_pointer(20, 21), rd_written_member_through_pointer(9), rd_struct_param(1, 6),
         rd_struct_const_init());
  printf("rw=%d\n", rw_struct_a(10, 20));
  printf("scalar=%d computed=%d array2=%d then=%d\n", rd_scalar_local(6), rd_scalar_computed(2, 3),
         rd_local_array_element(6), rd_struct_then_use(4, 5));
  return 0;
}
