# `.balign 0` segfaults the compiler

**Status:** ready to verify · **Severity:** crash · **Found:** 2026-12-13 (Sonnet review of `asm_parse_directive`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
GAS treats `.balign 0` as no alignment. tcc dies with SIGSEGV.

## Reproducer
`out/a.c`:

```c
// expect: 11 22 33
#include <stdio.h>
__asm__(".data\n"
        ".global tab_a\n"
        "tab_a:\n"
        ".long 11\n"
        ".long 22\n"
        ".balign 0\n"
        ".long 33\n"
        ".text\n");
extern int tab_a[];
int main(void)
{
  printf("%d %d %d\n", tab_a[0], tab_a[1], tab_a[2]);
  return 0;
}
```

GNU as: `.data` holds `0b000000 16000000 21000000` (prints `11 22 33`). `armv8m-tcc -c a.c`: Segmentation fault (rc 139); judge: `error`.

Pass: none (integrated assembler), so the result does not depend on the -O level.

## Root cause
`source/frontend/tccasm.c: asm_parse_directive` (lines 695-702). `n = 0` passes `(n & (n - 1)) != 0`; then `offset = (ind + n - 1) & -n` is 0 and `size = -ind`, which goes to `section_ptr_add`/`memset`.

Missing condition: `n == 0` must mean no alignment (size 0) before the offset is computed.

## Regression lock
none

## Likely fix
Treat `n == 0` as 1.

**Fix complexity:** S

## Fix (ready to verify)

- Problem: `asm_parse_directive` (`source/frontend/tccasm.c`) let `.balign 0`
  through the power-of-two check (`0 & (0 - 1) == 0`, so `!= 0` is false),
  then computed `offset = (ind + n - 1) & -n = 0` and `size = offset - ind`,
  a negative size for any non-empty section, which went to
  `section_ptr_add`/`memset` and segfaulted the compiler.
- Change: in the `is_align` branch, `n == 0` is treated as 1 (GAS semantics:
  an alignment of 0 aligns to 1 byte, i.e. no padding) before the check and
  the offset computation. `.align 0` / `.p2align 0` already reach this branch
  as 1 (`.align` on ARM is rewritten to p2align, `1 << 0 = 1`); only
  `.balign 0` arrives as 0, and the fix covers the whole family in one place.
- Test: tests/ir_tests/1008_asm_balign_zero_no_pad.c — the report's
  reproducer unchanged, plus zero-alignment at an odd offset in every spelling
  (`.balign 0`, `.balign 0, v`, `.align 0`, `.p2align 0`) and a non-zero
  `.balign 4` that must still pad. Fails on the unfixed compiler at -O0, -O1,
  -O2 and -Os (frontend, so level-independent): `bench/basecheck.py` shows the
  base ERROR at every level — its ERROR cell is the compiler's SIGSEGV during
  the compile (`make: *** [...1008....elf] Segmentation fault (core dumped)`);
  basecheck records a compile crash as ERROR, not FAIL, so its closing line
  ("the base passes this test") is a false negative for crash bugs. Verified
  directly: base `armv8m-tcc -ccompat {-O0,-O1,-O2,-Os} -c` → rc 139 (SIGSEGV)
  at all four levels; fixed tree → rc 0 at all four, pytest passes all four.
- Code size: finish.py: -O1 7291260 -> 7291260 (+0), -O2 6215960 -> 6215960
  (+0), -Os 6055194 -> 6055194 (+0); no function grew ("new 2" per level is
  the new test file's own functions). The fix only removes a crash path; no
  codegen changed.
- Not covered: a sibling crash found while probing this bug — an `extern`
  declaration of a `.global`-less asm label segfaults the compiler in
  `tcc_typesig_unit` (default mode, without `-ccompat`, every level; base
  crashes identically). Not fixed here; reported as
  `docs/bugs/asm-nonglobal-label-extern-crashes-typesig.md`. The test's
  `pad_at` label is referenced through `extern` and only compiles under
  `-ccompat` (the mode the IR harness uses); it does not trip that sibling
  because the harness never uses the crashing mode.
