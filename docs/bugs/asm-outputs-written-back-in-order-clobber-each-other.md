# Inline asm register outputs are written back one after another: an output whose home is another output's asm register overwrites it before it is saved

**Status:** ready to verify · **Severity:** correctness (miscompile, wrong code at every level) · **Found:** 2026-12-08 (Opus verification of the Sonnet review of `tcc_gen_mach_store_from_reg`) · **Reported by:** claude-opus-5-5 (program, verification)

## Summary
After the asm body, `asm_gen_code`'s epilog stores each register output to its home in operand order, one
`tcc_gen_mach_store_from_reg` (a `mov` for a register home) per output. When the allocator put an output's home in
a register that the asm used for a later output (`t` lives in r1, the asm wrote `u` in r1), the first `mov`
destroys the later output before it is copied. The prolog sequences the input loads as a parallel move (it orders
them and breaks cycles through the stack); the epilog does not. The common trigger is a call right after the asm
that takes the outputs as arguments: the homes are the argument registers r1-r3, the asm registers r0-r2.

## Reproducer
```c
#include <stdio.h>
// expect: 99 77 5
// expect: 5 99 77
__attribute__((noinline)) void g(int a)
{
  int t, u, w;
  __asm__("adds %0, %3, #1\n\tmovs %1, #77\n\tmovs %2, #5" : "=r"(t), "=r"(u), "=r"(w) : "r"(a));
  printf("%d %d %d\n", t, u, w);
}
__attribute__((noinline)) void h(int a)
{
  int t, u, w;
  __asm__("adds %0, %3, #1\n\tmovs %1, #77\n\tmovs %2, #5" : "=r"(t), "=r"(u), "=r"(w) : "r"(a));
  printf("%d %d %d\n", w, t, u);
}
int main(void)
{
  g(98);
  h(98);
  return 0;
}
```

| | output |
|---|---|
| stated (the asm sets t = a + 1, u = 77, w = 5) | `99 77 5` / `5 99 77` |
| tcc -O0, -O1, -O2, -Os | `99 99 99` / `99 99 77` |

Judge verdict `o0` (out/a3.c, stated output: the hosts do not build ARM asm); the levels were run on QEMU
(`tcc_run`). out/a2.c is the same asm with `t = u = w = 0` first: there -O0 happens to allocate differently and is
right, -O1/-O2/-Os print `99 99 99` (verdict `hit`).

`g` at -O0 (`arm-none-eabi-objdump -d`):
```
adds r0, #1        ; asm: t in r0
movs r1, #77       ;      u in r1
movs r2, #5        ;      w in r2
mov  r1, r0        ; save t to its home r1: u is lost
mov  r2, r1        ; save u (now t) to r2: w is lost
mov  r3, r2        ; save w (now t) to r3
bl   printf
```
In `h` the homes are t->r2, u->r3, w->r1: `mov r2, r0` destroys w before `mov r1, r2`.

## Root cause
Pass: none (backend inline asm emission; no TCC_DISABLE_PASS gate, wrong at -O0).
source/backend/arch/arm/thumb/arm-thumb-asm.c, `asm_gen_code` epilog, the "generate save code" loop (line 622 to
line 678): each output with `op->reg >= 0` is stored at once with `tcc_gen_mach_store_from_reg(op->reg, &mop)`
(line 674; arm-thumb-gen.c:980 hands it to `mach_writeback_dest`, a plain `mov` for a register home), without
checking whether `mop.u.reg.r0` is the `reg` of an output not yet stored. The prolog's input loads (lines 476-608)
are sequenced against exactly this hazard.

Missing condition: an output must not be written to a register that still holds another output's unsaved value
(the write-backs are a parallel move).

## Regression lock
none

## Likely fix
Collect the register-home outputs as (src = op->reg, dst = home) moves and emit them with the same sequencing the
prolog uses for loads: first the moves whose destination no pending move reads, and break a cycle through a scratch
or the stack. Memory homes can be stored first, as they read only their source register (and the address register,
which must then also not be a pending destination).

**Fix complexity:** M

## Fix (ready to verify)

- Problem: `asm_gen_code`'s epilog stored every register output to its home in
  operand order — one plain `mov` per output — without checking that the home it
  writes still holds another output's unsaved value. The write-backs are a
  permutation (with a call after the asm the homes are its argument registers, in
  the call's order, while the asm registers follow the constraint order), so the
  first `mov` destroyed a later output before it was copied. In the swap shape the
  second `mov` was then additionally elided by the `mov_equiv` cache the first one
  filled, so the value was lost without even a wrong copy.
- Change: the epilog classifies each output store (register home, save slot,
  memory home, store through a pointer, memory the asm wrote itself) and emits
  them as the parallel move they are, with the sequencing the prolog already uses
  for the loads: a store is emitted only once no pending store still reads its
  destination, and a cycle is broken by parking one source on the stack and
  popping it into its home. A store that writes no register is never a
  destination anyone reads, so it is never blocked and goes first, reading its
  source before any move overwrites it. The park pair goes through
  `ot_check(th_push/th_pop)` rather than raw halfwords, because the pop writes a
  register and the register-content caches the stores filled must not go on
  believing it holds what they left there. The kinds, encodings, `out_reg` and
  save-slot logic are otherwise unchanged.
- Test: tests/ir_tests/1010_asm_output_writeback_order.c (fails on the unfixed
  compiler at -O0, -O1, -O2 and -Os: `99 99 99` where `99 77 5` is stated). It
  keeps the reproducer's `g` and `h` unchanged and adds the neighbouring shapes:
  out/a2.c (`g0`, right at -O0 before the fix), a two-output swap (`sw`, which
  needs the stack temporary), a four-output cycle whose last home is the register
  the first output used (`chain4`), and two shapes that must keep emitting
  nothing (`one`, `keep`).
- Code size: finish.py totals -O1 7293692 → 7293692 (+0, 0.000%), -O2 6218454 →
  6218454 (+0), -Os 6057684 → 6057684 (+0); no function grew. The only new
  instructions are the 6 bytes of the park pair in the new test's own `sw` and
  `chain4`, which the base CSV has no entry for.
- Not covered: docs/bugs/asm-input-load-park-pop-outside-ot.md — the prolog's
  cycle park emits its push/pop as raw halfwords outside `ot()`, so the
  register-content caches keep stale beliefs about the popped register. The
  prolog's load *ordering* itself was already correct and is untouched.
