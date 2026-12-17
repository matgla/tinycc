// Inline asm memory operands ("m") whose operand's address is built with an
// arithmetic step: a member of a NESTED local struct ("m"(p.in.b)) and a member
// read through a POINTER to a local struct ("m"(q->b)).
//
// The front end saves such an operand's SValue as a deref of the address temp
// (`T5 <-- T3 ADD #8`, then the ASM_INPUT marker derefs T5).  deref_indexed_fusion
// folds that deref into a LOAD_INDEXED and rewrites the marker to the load's
// result; sl_forward / sra then replace the load with the slot's VALUE, so the
// marker names a plain value vreg and codegen lowers the saved SValue instead of
// rebuilding the operand: at -O1, -O2 and -Os `ldr r0, %1` reads through a
// register nobody set.  A marker consumes the OBJECT, not a value, so the fold
// must leave it alone (docs/bugs/asm-memory-operand-read-forwarded-to-a-value.md).
// Neighbouring shapes the fix must keep right: the nested member also read by C
// afterwards, "+m" on a nested member, a nested member written through and read
// through a pointer to the inner struct, and a plain load through a pointer
// member -- the fold still fires for ordinary consumers.
#include <stdio.h>

#if defined(__arm__)
#define RD(r, m) __asm__("ldr %0, %1" : "=r"(r) : "m"(m))
#else
#define RD(r, m) __asm__("movl %1, %0" : "=r"(r) : "m"(m))
#endif

/* the report's reproducer, first shape: a member of a nested local struct */
__attribute__((noinline)) int h(int x, int y)
{
  struct outer { int z; struct { int a, b; } in; } p = { x, { y, y + 1 } };
  int r;
  RD(r, p.in.b);
  return r;
}

/* the report's reproducer, second shape: a member read through a pointer to
 * the local struct */
struct pair { int a, b; };
__attribute__((noinline)) int e(int x, int y)
{
  struct pair p = { x, y };
  struct pair *q = &p;
  int r;
  RD(r, q->b);
  return r + p.a;
}

/* the nested shapes, with the struct named so the inner struct's type is one
 * type across the functions */
struct nest { int z; struct inner { int a, b; } in; };

/* the nested member read by C afterwards too */
__attribute__((noinline)) int nested_then_use(int x, int y)
{
  struct nest p = { x, { y, y + 1 } };
  int r;
  RD(r, p.in.b);
  return r + p.in.b * 2;
}

/* "+m" on a member of the nested struct */
__attribute__((noinline)) int rw_nested(int x)
{
  struct nest p = { 1, { 2, x } };
#if defined(__arm__)
  asm volatile("ldr r0, %0\n\tadds r0, r0, #5\n\tstr r0, %0" : "+m"(p.in.b) : : "r0");
#else
  asm volatile("movl %0, %%eax\n\taddl $5, %%eax\n\tmovl %%eax, %0" : "+m"(p.in.b) : : "eax");
#endif
  return p.in.b + p.in.a;
}

/* the nested member written through a pointer to the inner struct first */
__attribute__((noinline)) int nested_written_through_ptr(int x)
{
  struct nest p = { 1, { 2, 3 } };
  int *pb = &p.in.b;
  *pb = x;
  int r;
  RD(r, p.in.b);
  return r;
}

/* the same nested member read through a pointer to the inner struct */
__attribute__((noinline)) int nested_read_through_ptr(int x, int y)
{
  struct nest p = { x, { y, y + 1 } };
  struct inner *pi = &p.in;
  int r;
  RD(r, pi->b);
  return r + p.z;
}

/* a plain load through a pointer member, no asm: the fold must still fire */
__attribute__((noinline)) int plain_ptr_load(int x, int y)
{
  struct pair p = { x, y };
  struct pair *q = &p;
  return q->b * 3 + q->a;
}

int main(void)
{
  printf("%d %d\n", h(1, 5), e(3, 4));
  printf("then=%d rw=%d wr=%d rd=%d plain=%d\n",
         nested_then_use(2, 7), rw_nested(10), nested_written_through_ptr(9),
         nested_read_through_ptr(2, 8), plain_ptr_load(3, 4));
  return 0;
}