# `asm goto` with outputs: the output is stored only on the fall-through path, not when the asm jumps to a label

**Status:** open · **Severity:** correctness (miscompile, every level) · **Found:** 2026-12-07 (Sonnet review of `asm_instr`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
GCC (11+) and clang make `asm goto` outputs valid on the label edges as well as on fall-through. tcc emits the
ASM_OUTPUT stores after INLINE_ASM only, on the fall-through path; when the asm branches to a label, the C variable
keeps its old value.

## Reproducer
```c
#include <stdio.h>
#ifdef __arm__
#define SETJ "mov %0, #5\n\tb %l[L]"
#else
#define SETJ "movl $5, %0\n\tjmp %l[L]"
#endif
__attribute__((noinline)) int f(int a)
{
  int x = a;
  asm goto(SETJ : "=r"(x) : : : L);
  return x + 100;
L:
  return x;
}
int main(void) { printf("%d\n", f(1)); return 0; }
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `5` |
| tcc -O0, -O1, -O2 | `1` |

-O0 code of `f`: `mov r4, r0` (x = a); asm `mov.w r0, #5; b.w L`; then `mov r4, r0` (the output store) on the
fall-through only; the label block returns the old r4.

Judge verdict `o0` (out/g1.c). out/g2.c is the global form (`"=r"(G)`): hosts `5`, tcc -O0 and -O1 `0`; the
`ldr r3, =G; str r0, [r3]` store sits after the branch.

## Root cause
Pass: none (front end IR emission).
- source/frontend/tccasm.c:2228-2230: the ASM_OUTPUT markers are emitted once, after `tcc_ir_put_inline_asm`; the label
  edges recorded at 2082-2097 leave from the INLINE_ASM, before them.
Missing condition: each `asm goto` label edge must carry the output stores too (or outputs must be rejected/diagnosed
with labels).

## Regression lock
none

## Likely fix
For an `asm goto` with outputs, route each label through a per-edge stub that performs the output stores before jumping
to the user label (what GCC does), or emit the outputs once at a join the label edges also pass through.

**Fix complexity:** M
