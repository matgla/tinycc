# The write summary claims bytes that the function's inline asm reads before it writes them

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (review of `run_dead_store_and_cleanup`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

`set` reads `*p` with an inline asm and then stores to `*p`. The write summary of `set` sees only the store, so
`dead_init_via_call` deletes the caller's initialisation of the slot. The asm then reads an uninitialised word.

## Reproducer

Program: `out/fws1.c` in this review directory.

```c
#include <stdio.h>
int seen;
__attribute__((noinline)) void set(int *p)
{
  int old;
#ifdef __TINYC__
  asm volatile("ldr %0, [%1]" : "=r"(old) : "r"(p) : "memory");
#else
  old = *p;
#endif
  *p = 1;
  seen = old;
}
__attribute__((noinline)) void f(int v) { int x[1]; x[0] = v; set(x); }
int main(void) { f(42); printf("%d\n", seen); return 0; }
```

| | output |
|---|---|
| gcc, clang, tcc -O0 | `42` |
| tcc -O1, -O2, -Os | `0` |
| tcc -O1, -O2 `-fno-dead-store-elim` | `42` |

IR of `f` after `ZZ_dead_init_via_call` (-O2): the `StackLoc[-8] <-- T0 [STORE]` present before is now `NOP`, in front of
`PARAM0 Addr[StackLoc[-8]]; CALL set`.

## Root cause

Pass: dead_init_via_call (option-gated by `opt_dead_store`, `-fno-dead-store-elim`; function_pipeline.c:188-190).
`source/opt/flat/ipa/func_write_summary.c:tcc_ir_compute_func_write_summary`, the scan from line 254. It stops at jumps,
calls and returns, and counts as a read only a src1/src2 operand with `is_lval` (lines 274-279). `INLINE_ASM` reads memory
through a register value and is neither, so the scan goes on and the following STORE sets `must_write`.

Missing condition: no instruction before the store may read memory in a way the operands do not show (inline asm).

This is not one of the two reads (through a global pointer, by an index) in `func-write-summary-misses-reads-and-rewrites.md`;
a fix that handles only pointer and indexed operands would leave it.

## Regression lock

None.

## Likely fix

End the scan at any op with an asm or other unmodelled memory hazard (`INLINE_ASM`, `SETJMP`, `BUILTIN_APPLY`, ...), by
asking `ir_op_has` for the hazard bits instead of listing control-flow ops. Only the asm case has a program.

**Fix complexity:** S
