# `imm_cache` survives into the next function after a tail call: constants are read from registers that never got them

**Status:** open · **Severity:** correctness (miscompile, every level) · **Found:** 2026-12-08 (Sonnet review of `fold_known_bits64`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A function that ends in a tail call (`b.w`) leaves the backend's constant cache filled. If the next function takes the
skip-dry-run path, nothing clears the cache, and its code uses a register as if it still held the earlier constant.

## Reproducer
`out/constleak32.c`:
```c
#include <stdio.h>
#define N __attribute__((noinline))
int G, H;
N int id(int a,int b){ return a+b; }
N int r5(void){ return id(100000,100000); }
N void r6(void){ G=100000; H=100000; }
int main(void){ printf("%d\n",r5()); r6(); printf("%d\n",G); printf("%d\n",H); return 0; }
```

| | output |
|---|---|
| host compilers | `200000 100000 100000` |
| tcc -O0 (judge `o0`) | `200000 7 7` |

At -O1 the object has the same defect (`armv8m-tcc -O1`, objdump):
```
r6:  ldr  r0, [pc, #4]   ; &G
     str  r1, [r0, #0]   ; r1 was never written in r6
     str  r1, [r0, #4]
```
64-bit form: `out/constleak.c` (judge `o0`: second line `0` instead of `ffffffffffffffff`). `out/y.c` (judge `hit`,
-O1/-O2/-Os) is the same defect: its `r6` is `mov r0, r1; strd r0, r1, [r3]`.

Verification (claude-opus-5-5): `tcc_run` gives the same wrong lines (constleak32.c -O0 `200000 7 7`, -O1 `200000 0 0`;
constleak.c -O0 `0`; y.c -O1 `0`). Whether a given build shows it depends on the layout: `armv8m-tcc -O0 -c` of
constleak32.c emits a correct `r6` without `-ffunction-sections` and the wrong one with it (the judge builds with
`-ffunction-sections`); `-O1 -ffunction-sections -c` of `out/s.c` gives a correct `r6`, while the judge's one-step
compile-and-link of the same file gives `mov r0, r1; strd r0, r1, [r3]` (judge `hit`, out/i.c and out/s.c too).

## Root cause
Pass: none (backend, Thumb code generation).
source/ir/codegen.c, `tcc_ir_codegen_generate`: with `can_skip_dry_run` (4646-4836, `pass_start = 2`) neither
`dry_run_start` nor `dry_run_end` runs, and those are what call `imm_cache_reset_all()`.
source/backend/arch/arm/thumb/arm-thumb-frame.c:319, the function prologue, resets `mov_equiv` and the global symbol
cache but not `imm_cache`. A `bl` resets the cache; that the tail-call `b.w` does not, and that the skipped dry run is what leaves the cache
filled, is an inference from the code (no disabling run isolates it).
Missing condition: no `imm_cache` entry is valid at the first instruction of a function.

## Regression lock
none

## Likely fix
Call `imm_cache_reset_all()` next to `mov_equiv_reset_all()` in the prologue (arm-thumb-frame.c:319). Check the
store/load cache (`tcc_gen_machine_strldr_cache_reset`) for the same gap.

**Fix complexity:** S
