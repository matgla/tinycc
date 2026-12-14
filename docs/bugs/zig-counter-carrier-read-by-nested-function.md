# canonicalize_zig_counter deletes every write of the carrier B although a nested function reads it

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-14 (Sonnet review of `canonicalize_zig_counter`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

"B is mentioned nowhere else" is tested by scanning the function's instructions for B's vreg. A nested function that
reads B through the static chain names it in no instruction of the parent. The rewrite moves the init to A and NOPs the
latch copy, so B is never written and the nested function reads garbage. (`&B` is safe: its `LEA` mentions B.)

## Reproducer

`out/p10.c` (GNU nested function; clang cannot build it, so the output is stated; gcc -O2 -m32 prints it):

```c
#include <stdio.h>
__attribute__((noinline)) int f(int n)
{
  int B, A;
  int s = 0;
  __attribute__((noinline)) int get(void) { return B; }
  B = 0;
loop:
  A = B;
  if (!(A < 1000))
    goto out;
  s += get() * n;
  A = A + 1;
  B = A;
  goto loop;
out:
  return s;
}
int main(void) { printf("%d\n", f(1)); return 0; }
```

| level | output |
|---|---|
| gcc -O2, tcc -O0, tcc -O1 | `499500` |
| tcc -O2, tcc -Os | **`-2125915648`** |

Pass: `ssa:loop_unroll` (no difference with it disabled). IR of `f` after it has neither `B = 0` nor `B = A`:

```
0001: V1 <-- #0 [ASSIGN]
0002: CMP V1,#1000
...
0008: CALL GlobalSym(1610) --> T0      get()
```

## Root cause

`source/opt/ssa/loop/loop_unroll.c`, `canonicalize_zig_counter`, lines 231-237: only `insn_mentions_vreg(ir, q, b)`.
The `addrtaken` flag, which a capture sets, is tested for the step destinations only (lines 252-254), not for B or A.

Missing condition: **B is neither address-taken nor captured by a nested function.**

## Regression lock

None.

## Likely fix

Refuse when `tcc_ir_vreg_flag_addrtaken_get(ir, b)`. The same test on A covers the two open `zig-counter-*` pointer
reports.

**Fix complexity:** S
