# An inline asm memory operand naming a member of a local struct reads through a register nobody set

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (second reading of `dce_dead_stackloc_stores`, a bystander) · **Reported by:** claude-opus-5-5

## Summary
`"m"(p.a)` with a local struct or union `p`: at -O1 and up the address of the operand is never put into the register the asm text names.
-O0 is right. Inline asm, -O1, -O2, -Os.

## Reproducer
```c
#include <stdio.h>
#if defined(__arm__)
#define RD(r, m) __asm__("ldr %0, %1" : "=r"(r) : "m"(m))
#else
#define RD(r, m) __asm__("movl %1, %0" : "=r"(r) : "m"(m))
#endif
__attribute__((noinline)) int f(int x, int y)
{
  struct { int a, b; } p = { x, y };
  int r;
  RD(r, p.a);
  return r;
}
int main(void) { printf("%d\n", f(3, 4)); return 0; }
```

Hosts and tcc -O0: `3`; tcc -O1, -O2, -Os: garbage (an address or what it holds). Code at -O1:
```
strd r0, r1, [sp]
ldr  r0, [r0, #0]       ; r0 is x, not &p.a;  -O0 has `add r0, sp, #16` before it
```
None of the 259 pass names in the sources (TCC_DISABLE_PASS) makes it right, so no single pass is at fault. Wider operands (`"m"(u.q)`, 64-bit): out/s2_asm4.c; `p.b`: out/s2_asm5.c.
An operand that is a plain scalar local (`"m"(q)`) is right (out/s2_asm3.c, g and h).

## Root cause
The front end saves the operand's SValue, `T2***DEREF***` with `T2 <-- Addr[StackLoc[-12]]`, and emits an ASM_INPUT marker for it. Propagation rewrites
the marker to `StackLoc[-12]` and T2's definition goes as dead (IR before and after the flat pipeline, `-dump-ir`). `source/ir/codegen.c`,
`tcc_ir_asm_inputs_from_ir`, line 1257 rebuilds an operand from its marker only when the constraint is none of `mQoV<>`: for a memory operand the saved SValue is used, with
the vreg T2 that has no register any more.

Missing condition: **the vreg in the saved SValue of a memory operand is still defined at the asm statement**.

## Regression lock
None.

## Likely fix
In `tcc_ir_asm_inputs_from_ir`, for a memory constraint whose saved value is a deref of a TEMP, take the address from the marker too when it names a frame slot (VT_LOCAL | VT_LVAL) or another
vreg; "+m" and "=m" outputs with `addr_read` need the same. Or mark such a TEMP as not to be propagated into an ASM_INPUT.

**Fix complexity:** M
