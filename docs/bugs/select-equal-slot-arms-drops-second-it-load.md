# SELECT with both arms in one frame slot: the second load of the ITE is dropped, the next instruction becomes conditional

**Status:** open · **Severity:** correctness (miscompile, unbalanced stack) · **Found:** 2026-12-03 (a generated program from the review of `ssa_opt_expose_sym_loads`) · **Reported by:** claude-opus-5-5

## Summary

`c ? x : x` with `x` in a frame slot. The backend emits `ITE` for two loads, then leaves the second out, because the first has just
loaded the same slot into the same register. The instruction after the SELECT becomes the second of the block. Seen at -O0 only; at
-O1, -O2 and -Os the same programs give the right result.

## Reproducer

```c
#include <stdio.h>
int s;
__attribute__((noinline)) int k(int c, int x) { int *a = &x; s = a == 0; return c ? x : x; }
int main(void) { printf("%d\n", k(0, 5)); printf("%d\n", k(1, 5)); return 0; }
```

clang and gcc: `5`, `5`. tcc -O0: `5`, `1`, exit code 1.

```
ite   eq
ldreq r0, [sp, #4]
addne sp, #8          the epilogue: runs on one path only
bx    lr
```

`if ((c ? x : x) > 1)` swallows the `cmp` in the same way (`cmpgt r0, #1`).

No address needs to be taken: an inner `if`/`else` with equal arms puts `y` in a frame slot at -O0 (program from the group
review of `phi.c`, Kimi K3.1 Pro, 2026-12-04):

```c
__attribute__((noinline)) int h(int c, int x) { int y = 7; if (c) { if (x) y = x; else y = x; } return y; }
```

`h(1, 5)`: hosts `5`, tcc -O0 `7`. The arms are `ldr r0, [sp, #4]; str r0, [sp, #0]` each; the ITE gets `ldrne` and `streq`.
The same body under `switch (c) { case 0: ... case 1: break; }` fails in the same way.

## Root cause

`source/backend/arch/arm/thumb/arm-thumb-emit.c`, `tcc_machine_load_spill_slot` (1457): the "same register, same slot, nothing emitted
since" shortcut (1469-1475, `ir->spill_cache.last_emit_*`) returns without emitting. It does not look at `pool_flush_it_pending`.
`tcc_gen_machine_select_mop` (`arm-thumb-call.c`, 4495-4507) emits both arms inside the `ITE` through `select_emit_inline` and
`mach_load_slot`, and relies on one instruction for each.

`strldr_cache_try_match_ldr`, `frame_word_pair_rewind` and `ot_check_mov_reg` have the guard; this shortcut does not.

Missing condition: **no instruction is left out while an IT block is pending**.

The opposite direction (the last conditional load is recorded, then an unconditional load of the same slot is skipped) was tried with
five small functions at -O0 and gave no difference. The code does not exclude it: the record at 1488-1494 is made inside an IT block
too.

It does happen for a symbol address (`load_full_const`, below), program from the group review of `branch.c` by MiniMax-M4,
2026-12-04, `-O0 -fno-pic`:

```c
int g, h;
__attribute__((noinline)) int f(int c) { int *p = c ? &g : &h; return p == &g; }
```

`f(0)`: hosts `0`, tcc `1`. `ldreq r1, =h` / `ldrne r1, =g` record `imm_cache[r1] = &g` although the `ne` load may not have
run, and the compare's own `&g` becomes `mov r3, r1`: `cmp r1, r3` is always equal.

## Regression lock

None.

## Likely fix

Not tried. Skip the shortcut when `pool_flush_it_pending != 0`, and do not record an access made inside an IT block
(`th_ot_last_in_it`, as `frame_word_note` does). A SELECT whose arms are the same operand could also become a plain load, but that
does not replace the guard.

**Fix complexity:** S

## Second way: both arms are the address of one symbol (-fno-pic, every level)

Program from the review of `tcc_ir_opt_returnvalue_merge`, plain C:

```c
#include <stdio.h>
int g1 = 1, g2 = 2;
__attribute__((noinline)) int *f2(int c) { if (c == 0) return &g1; if (c == 1) return &g2; return &g2; }
int main(void) { int *a = f2(0); int *b = f2(1); int *c = f2(2); printf("%d %d %d\n", a == &g1, b == &g2, c == &g2); return 0; }
```

Hosts and tcc -O0: `1 1 1`. tcc -O1, -O2, -Os with `-fno-pic -mno-sb-relative-got` (the IR tests' build): no output. `r = c == 1 ? &g2 : &g2` written
as `if`/`else` is wrong at -O0 too.

```
cmp   r0, #1
ite   eq
ldreq r0, [pc, #0]
bxne  lr
```

Here the shortcut is in `load_full_const` (`arm-thumb-emit.c`, 2039: `imm_cache[r]` already holds `&sym + imm`, return). The plain-constant shortcut in
`tcc_machine_load_constant` (2455) has the same shape; two equal integer constants gave no difference. A fix needs the guard in all three.
