# asm cbz/cbnz to a forward Thumb function label fails to link ("misaligned: offset 1")

**Status:** ready to verify · **Severity:** rejects-valid (link error) · **Found:** 2026-12-14 (Sonnet review of `relocate`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

**Fix complexity:** S

## Summary
`cbz r, t`, where `t` is defined later and typed as a Thumb function (`.thumb_func` / `.type t, %function`), stops the
link with `R_ARM_THM_JUMP6 (cbz/cbnz) target out of range or misaligned: offset 1 (0..126, even)`. GNU as/ld accept it.
The target is in range and even; the odd offset is the Thumb bit of the symbol value.

## Reproducer
Program `out/cbzfn.c`:

```c
#include <stdio.h>
__attribute__((noinline)) int f(int a)
{
  int r;
#ifdef __arm__
  __asm__ volatile("movs %0, #1\n\t"
                   "cbz %1, cbz_target\n\t"
                   "adds %0, %0, #1\n\t"
                   ".thumb_func\n\t"
                   ".type cbz_target, %%function\n"
                   "cbz_target:\n\t"
                   "adds %0, %0, #10"
                   : "=&l"(r) : "l"(a) : "cc");
#else
  r = a ? 12 : 11;
#endif
  return r;
}
int main(void)
{
  printf("%d\n", f(0));
  printf("%d\n", f(1));
  return 0;
}
```

| build | result |
|---|---|
| hosts (C model of the asm) | `11` `12` |
| arm-none-eabi-gcc -O1 -c (GNU as) | assembles; `cbz r0, <cbz_target>` = `b100` |
| tcc -O0 (judge: error) | link error, `offset 1` |

A reduced `.s` form (`cbz r0, t; nop; .thumb_func; .type t,%function; t: bx lr`, `out/c.s`) gives the same error from
`armv8m-tcc` at -O0, -O1, -O2 and -Os, and links with `arm-none-eabi-as` + `ld`.

## Root cause
Pass: none (linker). `source/backend/arch/arm/arm-link.c:relocate`, `case R_ARM_THM_JUMP6` (lines 277-298):
`x = val - addr - 4` (line 286) keeps bit 0 of an STT_FUNC Thumb symbol, and the `(x & 1)` test (line 288) rejects it.
The assembler strips that bit only for a target already defined (`arm-thumb-asm.c`, the `asm_sym_here` branch); a
forward label always goes through the relocation.

Missing condition: the Thumb bit of the target symbol must not be part of a CBZ/CBNZ branch offset.

Not the same as `asm-cbz-forward-label-addend-dropped.md` (the addend in the same case) or
`thm-pc12-literal-load-keeps-thumb-bit.md` (literal loads).

## Regression lock
tests/ir_tests/1012_asm_cbz_thumb_func_forward.c (cbz and cbnz to a forward `.thumb_func` label, -O0/-O1/-O2/-Os)

## Likely fix
In the `R_ARM_THM_JUMP6` case use `x = (val & ~1) - addr - 4`. A real odd target (an addend of 1) cannot occur
through `val` alone today, because the addend is not carried (see the report above).

## Fix (ready to verify)

- Problem: `source/backend/arch/arm/arm-link.c:relocate`, `case R_ARM_THM_JUMP6` computed the branch offset as
  `val - addr - 4`, keeping bit 0 of an STT_FUNC Thumb symbol (the Thumb bit the assembler sets in `st_value` for
  `.thumb_func`/`.type X, %function` labels). The `(x & 1)` alignment check then rejected every forward `cbz`/`cbnz`
  to such a label with "target out of range or misaligned: offset 1", although the target was in range and even.
- Change: mask the Thumb bit out of the symbol value before computing the offset: `x = ((val & ~1) - addr - 4)`.
  An addend of 1 cannot arrive through `val` alone (the addend is not carried — the sibling report below), so the
  mask cannot hide a genuinely odd target.
- Test: tests/ir_tests/1012_asm_cbz_thumb_func_forward.c — the report's reproducer unchanged (cbz), plus a cbnz
  sibling through the same relocation. On the unfixed compiler the link fails at -O0, -O1, -O2 and -Os with
  `tcc: error: R_ARM_THM_JUMP6 (cbz/cbnz) target out of range or misaligned: offset 1 (0..126, even)`; it passes at
  all four levels on the fixed compiler. Note: `bench/basecheck.py` shows the base as `ERROR` (not `FAIL`) at every
  level because a failed link stops `run.py` before it prints `Exit code:` — the expected signal for a
  rejects-valid linker bug; the link error above was confirmed by hand on the base tree.
- Code size: finish.py totals +0 B at -O1/-O2/-Os (7299166 / 6224494 / 6063688, no function grew; the 5 "new"
  functions are the new test file itself). The fix is in the linker, so no optimised code changed.
- Not covered: the two siblings the report names stay open —
  `docs/bugs/asm-cbz-forward-label-addend-dropped.md` (the addend of `label+N` in the same case is not carried) and
  `docs/bugs/thm-pc12-literal-load-keeps-thumb-bit.md` (R_ARM_THM_PC12/PC8 literal loads keep the Thumb bit). The
  `R_ARM_THM_JUMP24`/`R_ARM_THM_PC22` case in the same function also keeps bit 0 of `val`, but its `(x >> 1)`
  halfword encoding truncates the bit harmlessly, so branches/calls to forward Thumb-function symbols link
  correctly; nothing to report there.
