# dup_diamond's VAR rename misses src1 of an op without a destination

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `dd_apply`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`ssa:dup_diamond` renames the second diamond's VAR W to the first one's V and deletes W's stores. For ops with no
destination (FUNCPARAMVAL, RETURNVALUE, CMP, TEST_ZERO, ...) the rename does not visit src1, so the read stays on W,
which nothing writes any more.

## Reproducer
`out/par.c`:

```c
#include <stdio.h>
static void get(unsigned *o, unsigned *m, int c) { if (c) *o = m[0]; else *o = m[1]; }
__attribute__((noinline)) void use(unsigned x) { printf("%u\n", x); }
unsigned g;
__attribute__((noinline)) void f(unsigned *m, int c, unsigned k)
{
  unsigned v, w;
  get(&v, m, c);
  get(&w, m, c);
  g = v + k;
  use(w);
}
int main(void)
{
  unsigned a[2] = {11, 22};
  f(a, 0, 100);
  f(a, 1, 200);
  printf("%u\n", g);
  return 0;
}
```

| | output |
|---|---|
| gcc, clang (hosts) | `22 11 211` |
| tcc -O0 | `22 11 211` |
| tcc -O1, -O2, -Os | `268457040 268457040 211` |
| tcc -O1, `TCC_DISABLE_PASS=ssa:dup_diamond` | `22 11 211` |

The judge's verdict is `hit` (irexec bisect: `ssa:dup_diamond`). The IR dump after the pass (`out/par.dump`) still has
`PARAM0[call_2] V1` while V1's stores are NOPs. A 64-bit variant (`out/gg.c`, three copies of a 64-bit
conditional getter feeding a loop) is wrong at -Os only (`18077455196392259548 ...` for `20607253085891 ...`) and right
with `ssa:dup_diamond` disabled.

## Root cause
Pass: `ssa:dup_diamond`.
`source/opt/ssa/cfg/dup_diamond.c: dd_rename_var_reads`, lines 443-449: slot `s` is taken as
`iroperand_pool[operand_base + s]`. That holds only for ops with a destination; without one, src1 sits at
`operand_base + 0` and src2 at `operand_base + 1` (`source/ir/tccir.h:1760`, `tcc_ir_op_get_src1` uses offset
`has_dest`). So src1 is never visited, and `slots[1]`/`slots[2]` point at the next operand or into the next
instruction's operands (or past the pool for the last one). The matcher `dd_vars_ok` (line 408) reads operands
through `dd_slot`, the correct accessors, so it approves a rewrite that `dd_rename_var_reads` does not carry out.
(That some other reads are renamed only by this off-by-one accident is an inference from the code.)

Missing condition: every operand that `dd_vars_ok` accepted as a read of W is rewritten.

## Regression lock
none

## Likely fix
Address the slots as `dd_slot` does: src1 at `operand_base + has_dest`, src2 at `operand_base + has_dest + has_src1`
(use `tcc_ir_op_get_src1/src2` + the setters), the fourth operand at `+3` only for `IROP_A_SLOT3`.

**Fix complexity:** S
