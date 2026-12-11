# `block_copy_init` folds a store that a `goto` lands on into the initializer's BLOCK_COPY, and the jump path loses it

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of `tcc_ir_opt_block_copy_init`) · **Reported by:** MiniMax-M4 (programs), Claude Opus 5.5 (judged, written up)

## Summary

`tcc_ir_opt_block_copy_init` (`source/opt/flat/memory/block_copy_init.c`, run as part of `ssa:mem_init`) takes a
`memset(stack, 0, N)` and the run of constant stores after it, writes one image of the bytes, puts one
`BLOCK_COPY` at the first store and NOPs the rest. The run scan (lines 222-275) stops at the first instruction that
is not a constant store into the object, but not at a jump target. A store that a `goto` lands on is folded into the
image and NOPped, so on the jump path it never happens.

## Reproducer

`-O1`, `-O2`, `-Os` wrong; `-O0` and the hosts right. Judged `hit` against `tcc_ir_opt_block_copy_init`
(2026-12-04); the IR interpreter names `block_copy_init`; `TCC_DISABLE_PASS=ssa:mem_init` gives the right output.

```c
#include <stdio.h>
union u { struct { int w; int pad[21]; } s; short h; };
__attribute__((noinline)) unsigned f(int k)
{
  if (k)
    goto L;
  union u x = { .s = { 0x11223344 } };
L:
  x.h = 0x1234;
  {
    const unsigned char *p = (const unsigned char *)&x;
    if (k == 0)
      return (unsigned)p[0] | ((unsigned)p[1] << 8) | ((unsigned)p[2] << 16) | ((unsigned)p[3] << 24);
    return (unsigned)p[0] | ((unsigned)p[1] << 8);
  }
}
int main(void) { printf("%08x\n", f(1)); printf("%08x\n", f(0)); return 0; }
```

| compiler | output |
| --- | --- |
| clang -O0 (ASan+UBSan), clang -O2, gcc -O2, tcc -O0 | `00001234` `11221234` |
| tcc -O1, -O2, -Os | `00000001` `11221234` |

The jump past the initializer is valid C (not a VLA). With `k = 1` `x` is indeterminate except `x.h`, and only
`x.h`'s two bytes are read, so `0x1234` is required. With the store at the label gone, the read gets stack garbage.

IR of `f` before and after `block_copy_init`:

```
0001: JMP to 8  if "!="                        0001: JMP to 8  if "!="
0003: PARAM0[call_0] Addr[StackLoc[-92]]       0003: NOP
   ...                                            ...
0006: CALL GlobalSym(705) CALL #3              0006: NOP
0007: StackLoc[-92] <-- #287454020 [STORE]     0007: StackLoc[-92] <-- GlobalSym BLOCK_COPY #88
0008: StackLoc[-92] <-- #4660 [STORE]          0008: NOP          <- label L, target of the JMP at 1
```

## Root cause

The run loop (`for (int j = i + 1; ...)`) skips NOPs and breaks on anything that is not a constant store into the
object, but never looks at `is_jump_target`. A store with another predecessor than the memset's straight line
belongs to more than the initializer. The same gap applies when the label is on the first store of the run: the
jump path then runs the whole `BLOCK_COPY` instead of one store, and overwrites bytes the source keeps (from the code, no program tried).

## Regression lock

None.

**Missing condition:** no instruction from the memset's first parameter to the last folded store (NOPs included)
is a jump target.

## Likely fix

In the run loop, `break` when `sq->is_jump_target` (before the NOP check, so a label on a NOP ends the run too),
and skip the memset when one of its PARAM instructions or the CALL is a jump target. Then `nstores < 2` drops runs
that end too early, as it does now.

**Fix complexity:** S
