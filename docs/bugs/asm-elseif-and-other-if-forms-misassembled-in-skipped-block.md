# `.elseif` and unsupported `.ifXX` forms are invisible to the conditional skipper: the wrong branch is assembled, silently

**Status:** ready to verify · **Severity:** correctness (miscompile) · **Found:** 2026-12-13 (Sonnet review of `asm_parse_directive`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
In a block being skipped, `.elseif` is ignored (so `.else` is taken instead), and a nested `.ifeq`/`.ifne`/`.ifc`/... does not raise the depth (so its `.endif` closes the outer block). Outside a skipped block these directives are not implemented at all.

## Reproducer
`out/e.c`:

```c
// expect: 2 9
#include <stdio.h>
__asm__(".syntax unified\n"
        ".thumb\n"
        ".data\n"
        ".global tab_e\n"
        "tab_e:\n"
        ".if 0\n"
        ".long 1\n"
        ".elseif 1\n"
        ".long 2\n"
        ".else\n"
        ".long 3\n"
        ".endif\n"
        ".long 9\n"
        ".text\n");
extern int tab_e[];
int main(void)
{
  printf("%d %d\n", tab_e[0], tab_e[1]);
  return 0;
}
```

`out/f.c`:

```c
// expect: 9 10
#include <stdio.h>
__asm__(".syntax unified\n"
        ".thumb\n"
        ".data\n"
        ".global tab_f\n"
        "tab_f:\n"
        ".ifdef not_defined_anywhere\n"
        ".ifeq 0\n"
        ".endif\n"
        ".long 1\n"
        ".endif\n"
        ".long 9\n"
        ".long 10\n"
        ".text\n");
extern int tab_f[];
int main(void)
{
  printf("%d %d\n", tab_f[0], tab_f[1]);
  return 0;
}
```

e.c: expected (GNU as) `2 9`, tcc prints `3 9`. f.c: expected `9 10`, tcc prints `1 9`. Judge: `o0` for both. Verified on QEMU: the same wrong output at -O0, -O1, -O2 and -Os.

Pass: none (integrated assembler), so the result does not depend on the -O level.

## Root cause
`source/frontend/tccasm.c: asm_skip_conditional` (lines 649-657) counts only `.if/.ifdef/.ifndef`, and `asm_parse_directive` has no `.elseif` or other `.ifXX` cases (no tokens in tcctok.h).

Missing condition: every GAS conditional opener and `.elseif` must be recognised while skipping.

## Regression lock
none

## Likely fix
Add the tokens; implement them, or at least count every `.if*` in the skipper and reject `.elseif` with an error.

**Fix complexity:** M

## Fix (ready to verify)

- Problem: the skipper (`asm_skip_conditional`) raised the nesting depth only for `.if`, `.ifdef` and `.ifndef` and
  ended a skipped branch only at `.else`, so inside a skipped block a nested `.ifeq`/`.ifne`/`.ifc`/... left its
  `.endif` to close the *outer* block, and `.elseif` was invisible so the `.else` branch was assembled instead.
  Outside a skipped block the forms had no tokens and no `case`s at all.
- Change: `tcctok.h` adds the missing spellings (`.ifeq`, `.ifne`, `.ifc`, `.ifnc`, `.elsec`, `.elseif`) and names the
  two ranges of the family — `.ifXX` openers, `.elseXX` continuations — so a new spelling cannot be left out of a
  condition. `tccasm.c`: `asm_skip_branch` counts every `.ifXX` opener and stops at any `.elseXX` of its own depth;
  `asm_cond_condition` reads the condition each form states (the 64-bit expression test for `.if`/`.ifeq`/`.ifne`/
  `.elseif`, the defined-symbol test for `.ifdef`/`.ifndef`, no condition for `.else`/`.elsec`, which is what GNU as
  accepts for `.elsec`); `asm_skip_conditional` walks the rest of the chain to the branch whose condition is true;
  `asm_skip_cond_rest` skips everything after the branch that was taken, so the branches of one conditional stay
  exclusive. `.ifc`/`.ifnc` are counted but their string comparison is refused rather than guessed (see below).
- Test: tests/ir_tests/1008_asm_elseif_and_if_forms_in_skipped_block.c (fails on the unfixed compiler at -O0, -O1,
  -O2 and -Os): e.c prints `3 9` instead of `2 9`, f.c prints `1 9` instead of `9 10`, and the chain and nesting
  cases print the `.else` branch or nothing where GNU as emits the `.elseif` branch. Its `.expect` is what the host
  GNU as makes of the same conditional assembly; the fixed compiler matches GNU as byte for byte in `.data` on the
  shapes checked by hand (a nested conditional inside a taken branch, two `.elseif` in one chain,
  `.ifndef`+`.elseif`+`.else`, `.elsec`, every `.ifXX` opener nested in a skipped block).
- Code size: -O1 7291260 → 7291260 (+0, +0.000%), -O2 6215960 → 6215960 (+0), -Os 6055194 → 6055194 (+0); no
  function smaller, none bigger, none gone (finish.py: "no function grew"; the single "new" function is the new
  test's own). The assembler is not an optimisation pass, so nothing was taken away.
- Not covered: `.ifc`/`.ifnc` — their nesting is counted, but their condition is refused with "unsupported assembler
  directive" where GNU as decides it: docs/bugs/asm-ifc-ifnc-string-comparison-not-evaluated.md. `.rept` has the same
  shape of defect in its own scan and is already reported: docs/bugs/asm-nested-rept-endr-not-found.md.
