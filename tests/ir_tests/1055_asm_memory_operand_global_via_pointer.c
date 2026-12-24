// Inline asm memory operands ("m") naming a global object through a pointer.
//
// `int *p = &g; asm(... "m"(*p))`: symref_prop folded the ASM_INPUT marker
// from `T0***DEREF***` to `GlobalSym(g)***DEREF***` (IROP_TAG_SYMREF,
// is_lval = 1) and DCE deleted the assignment that defined T0.
// asm_input_memory_source accepted only IROP_TAG_STACKOFF and IROP_TAG_VREG
// markers, so codegen kept the dead saved SValue and emitted `ldr r0, [r0]`
// through an uninitialized register at -O1, -O2 and -Os
// (docs/bugs/asm-input-memory-source-drops-symref.md).
//
// Two changes lock the fix: an asm memory marker is never rewritten into a
// symbol reference -- the symbol text lowers to a pc-relative literal that
// does not reach an object past +/-4 KB
// (docs/bugs/asm-memory-operand-global-symbol-out-of-pc12-range.md, open),
// while the vreg form materialises the address through the literal pool at
// any distance -- and asm_input_memory_source accepts a marker that still
// names a symbol directly, so such an operand names the object instead of
// reading a register nobody wrote.  Neighbouring shapes the fix must keep
// right: an array element through a folded pointer (the addend must
// survive), a local through a pointer (the frame-slot / live-register path),
// a pointer passed through a call, and a "+m" output.
//
// A global named directly ("m"(g)) is not tested here: its marker is a symbol
// reference from the front end and still fails to link past +/-4 KB
// (docs/bugs/asm-memory-operand-global-symbol-out-of-pc12-range.md, open).
#include <stdio.h>

#if defined(__arm__)
#define RD(r, m) __asm__("ldr %0, %1" : "=r"(r) : "m"(m))
#else
#define RD(r, m) __asm__("movl %1, %0" : "=r"(r) : "m"(m))
#endif

static int g = 42;
static int arr[4] = { 10, 20, 30, 40 };

/* the report's reproducer: a global read through a folded pointer */
__attribute__((noinline)) int f_ptr(void)
{
  int *p = &g;
  int r;
  RD(r, *p);
  return r;
}

/* an array element through a folded pointer: the addend must survive */
__attribute__((noinline)) int f_elem(void)
{
  int *p = &arr[2];
  int r;
  RD(r, *p);
  return r;
}

/* a local through a pointer: the frame-slot path, not a symbol marker */
__attribute__((noinline)) int f_local(int x)
{
  int v = x;
  int *p = &v;
  int r;
  RD(r, *p);
  return r;
}

/* the address arrives through a call: the marker is the parameter's own vreg */
__attribute__((noinline)) int f_param(int *q)
{
  int r;
  RD(r, *q);
  return r;
}

/* "+m" on a global through a pointer: the read-write marker keeps the same
 * path, the value round-trips through memory */
__attribute__((noinline)) int f_write(void)
{
  int *p = &g;
#if defined(__arm__)
  __asm__ volatile("ldr r0, %0\n\tadds r0, r0, #1\n\tstr r0, %0" : "+m"(*p) : : "r0");
#else
  __asm__ volatile("movl %0, %%eax\n\tincl %%eax\n\tmovl %%eax, %0" : "+m"(*p) : : "eax");
#endif
  return g;
}

int main(void)
{
  /* one statement per call: printf's argument order is unspecified and
   * f_write() changes g, so the reads must all happen before it */
  int a = f_ptr();
  int c = f_elem();
  int d = f_local(7);
  int e = f_param(&g);
  printf("%d %d %d %d\n", a, c, d, e);
  printf("%d\n", f_write());
  return 0;
}