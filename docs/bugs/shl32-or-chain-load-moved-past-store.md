# shl32_or_chain moves a memory operand of the OR past a store

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `tcc_ir_opt_shl32_or_chain`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`((X << 32) | *p) << 32` is rewritten to `*p << 32` at the position of the outer shift. The load that
was part of the OR now happens at the consumer, after any store made in between.

## Reproducer
```c
#include <stdio.h>
typedef unsigned long long u64;
static inline u64 f(u64 t, u64 *p) { *p = 7; return t << 32; }
__attribute__((noinline)) u64 i1(u64 a, u64 *p) { return f((a << 32) | *p, p); }
int main(void) {
  u64 m = 5;
  printf("%llx\n", i1(1, &m));
  return 0;
}
```
| build | output |
|---|---|
| gcc, clang, tcc -O0 | `500000000` |
| tcc -O1, -O2, -Os | `700000000` |
| tcc -O1, -O2 with `TCC_DISABLE_PASS=shl32_or_chain` | `500000000` (correct) |

(`out/shl.c`; `out/c.c` holds this case among six others that agree.)

IR before the pass, then after it (schematic; `out/shl.dump` has no section for this pass, so this is an inference from the code and the disabling run):
```
T2 <-- T0 OR T1***DEREF***          NOP
... T3***DEREF*** <-- #7 [STORE]    ... T3***DEREF*** <-- #7 [STORE]
T4 <-- T2 SHL #32                   T4 <-- T1***DEREF*** SHL #32
```

## Root cause
Pass: `shl32_or_chain` (disabling it gives the right output); `source/opt/flat/fusion/shl32_or_chain.c: tcc_ir_opt_shl32_or_chain`, line 122:
`keep_op` is copied from `or_def` to `i` with no look at the instructions between them.

Missing condition: the kept operand has the same value at `i` as at `or_def` (no store, call, asm or
redefinition of it or its address between them, on any path).

The same line also moves a volatile or other lvalue access. Line 125 NOPs the inner SHL whatever its
src1 is, so a volatile load held there is deleted: for
`u64 v1(volatile u64 *p, u64 y) { return ((*p << 32) | y) << 32; }` the -O1/-O2 code has no load at all;
with the pass off it has `ldrd`. (Seen in the disassembly of `out/v.c` at -O1, checked at verification: `v1` and `v2` are `mov r1, r0; movs r0, #0` with no load; with the pass off both keep the `ldrd`. The judge compares output only.)

## Regression lock
None.

## Likely fix
Skip when `keep_op.is_lval` (or require no store/call/asm/jump target between `or_def` and `i`), require
the same for a VAR/PARAM `keep_op` not being redefined, and skip when the inner SHL's src1 is a volatile
lvalue.

**Fix complexity:** S
