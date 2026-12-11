# ssa:licm_field_ptr: an `asm goto` that ends the block in front of the loop jumps past the hoisted load

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (function review of `fph_exec_check`) · **Reported by:** claude-sonnet-5-5

## Summary

`fph_exec_check` accepts the loop when the block in front of the header (`pb`) falls through into it and every other predecessor of the
header is dominated by it. It never asks how `pb` ends. When `pb` ends in an `asm goto` that names the header's label, the CFG has the
edge `pb -> hb` twice (fall-through and jump), so the test passes. The load is inserted at `header_idx`, but the label stays on the
header instruction, and the jump lands behind the inserted load: the loop reads a register nobody wrote. Wrong code at -O1, -O2 and -Os,
with or without the guard copy (`while` and `do`).

## Reproducer

Program: `out/asmgoto_preheader.c` (judge: hit), also `out/b1.c` (`while`). Judged with `-fno-pic -mno-sb-relative-got`.

```c
#include <stdio.h>
#ifdef __arm__
#define JMP "b.w %l0"
#else
#define JMP "jmp %l0"
#endif
struct S { int a; int b; };
__attribute__((noinline)) int f(struct S *p, int n)
{
  int s = 0, i = 0;
  asm goto(JMP : : : : top);
top:
  do {
    s += p->a;
    i++;
  } while (i < n);
  return s;
}
int main(void)
{
  struct S x = {7, 2};
  printf("%d\n", f(&x, 5));
  return 0;
}
```

| level | output |
|---|---|
| tcc -O0, gcc -O2, clang -O2 (ASan, UBSan clean) | `35` |
| tcc -O1, -O2, -Os | **`-2063597688`** (the register's old content) |

Right with `TCC_DISABLE_PASS=licm_field_ptr`. An `asm goto` in a block of its own that names a label inside the loop body
(`if (k) asm goto(...mid)` before the loop, `out/b3.c`) is refused: the loop's back edge is then not dominated by the header, and
the trace says `hb = -1` ("no cfg header").

## Root cause

After `ssa:licm_field_ptr`:

```
0002: VReg? <-- #0                     asm goto top: pb ends here
0003: T3 <-- P0 LOAD_INDEXED #0        new, at header_idx
0004: T0 <-- P0 [ASSIGN]               header; the label resolves here
0005: V0 <-- V0 ADD T3
```

`source/opt/flat/loop/licm.c`, `fph_exec_check` (1686-1703): `falls` is true (an INLINE_ASM block gets the edge to the next block,
`cfg.c` 87-93), `pq->op` is neither JUMP nor JUMPIF (1693-1694), and `p != pb` skips `pb` in the predecessor loop (1699), so the jump
edge of `pb` is never looked at. The scan in the caller (1856-1866) has no INLINE_ASM case either. The label of an `asm goto` is
found by the `orig_index` of its instruction (`licm-hoist-moves-label.md`), so inserting before the header leaves it behind the insertion.

Missing condition: **the block in front of the header has no edge to the header other than its fall-through** (no `asm goto` in `pb`
names the header's label).

Related: `licm-global-load-ignores-asm-goto-entry.md` in docs/bugs (the same missing
`asm goto` case in the global load hoist; it says the field pointer sibling stayed safe, which this program contradicts).

## Regression lock

None.

## Likely fix

`pq->op == TCCIR_OP_INLINE_ASM && tcc_ir_asm_goto_target(ir, pq, 0) >= 0` sets `hb = -1` at 1693, or the entry scan at 1856-1866 takes
`tcc_ir_asm_goto_target` into account (it also fixes
[licm-field-ptr-asm-goto-backedge-outside-range.md](licm-field-ptr-asm-goto-backedge-outside-range.md)).

**Fix complexity:** S
