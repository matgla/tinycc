# ssa:licm: hoisted code goes in front of a label on the preheader's closing jump, which an `asm goto` then skips

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (review of `tcc_ir_insert_instructions_before`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
When the preheader ends in a jump, `licm_run` inserts the hoisted code in front of that jump. It refuses if a `JUMP`/`JUMPIF`
targets that position, but does not look for a label there. `tcc_ir_insert_instructions_before` leaves the label on the jump, so an
`asm goto` naming it lands behind the hoisted code, and the loop reads temporaries nobody wrote on that path.

## Reproducer
Program: `out/e.c` (judge: hit), judged with `-fno-pic -mno-sb-relative-got`.

```c
#include <stdio.h>
__attribute__((noinline)) int f(int a, int b, int n, int c)
{
  int s = 0, i = 0;
  if (c) {
    s = 100;
#ifdef __TINYC__
    __asm__ goto("b %l[pre]" : : : : pre);
#else
    goto pre;
#endif
  }
  s = 1;
pre:
  goto head;
back:
  if (i >= n)
    return s;
head:
  s += (a * b) ^ (a + b);
  i++;
  goto back;
}
int main(void)
{
  printf("%d\n", f(3, 5, 4, 0));
  printf("%d\n", f(3, 5, 4, 1));
  return 0;
}
```

| level | output |
|---|---|
| gcc, clang (ASan, UBSan), tcc -O0 | `29`, `128` |
| tcc -O1, -O2, -Os | `29`, **`116`** |
| tcc -O1 with `TCC_DISABLE_PASS=ssa:licm` | `29`, `128` |

The levels and the disabled pass were run on QEMU with `tcc_run`.

IR after `ssa:licm` (the label `pre` stays with the jump at 10):
```
0006: V0 <-- #1
0007: T1 <-- P0 MUL P1      hoisted
0008: T2 <-- P0 ADD P1      hoisted
0009: T3 <-- T1 XOR T2      hoisted
0010: JMP to 19             `pre`: the asm goto lands here
```

## Root cause
Pass: `ssa:licm`.
`source/opt/flat/loop/licm.c`, `licm_run`, lines 2897-2909: the `insert_targeted` scan reads only `JUMP`/`JUMPIF` destinations.
Labels reached by `asm goto` (and by `goto *p`, not tried) are not examined.

Missing condition: no entry of any kind (jump, switch table, label) lands on the insert position when it is not the header.

## Regression lock
None.

## Likely fix
In the same test, also skip the loop if a label that is address-taken or named by an `asm goto` resolves to `insert_pos`
(`tcc_ir_asm_goto_target`, `label_pos`), or if `compact_instructions[insert_pos].is_jump_target` is set.

**Fix complexity:** S
