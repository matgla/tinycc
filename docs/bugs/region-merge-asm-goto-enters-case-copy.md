# region_merge makes a case copy read the switch selector, but an `asm goto` enters the copy with another selector

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of `tcc_ir_region_merge`) · **Reported by:** Claude Sonnet 5.5 (high, found), Claude Opus 5.5 (judged `hit` 2026-12-04)

## Summary

Two case bodies that differ only in a constant equal to their own case value (`gc = 1;` in `case 1`, `gc = 2;` in `case 2`) are merged
into one body that stores the switch selector instead of the constant. That is right only if the kept body is entered from
the switch table alone. The pass finds that out by counting `JUMP`/`JUMPIF` references (`caseval[i] = RM_MULTI` when `jrefs[i]`) and
fall-through; an `asm goto` that names the case label is not counted. The body is then entered by the asm goto with another selector and stores
that. Wrong code at -O1, -O2, -Os.

## Reproducer

Program: `b2.c` (in the review directory). Core:

```c
#define JMPL(l) asm goto("b %l0" : : : : l)       /* "jmp %l0" on the hosts */
__attribute__((noinline)) int f(int s, int c)
{
  int y;
  switch (s) {
  case 1: L1: gc = 1; y = g(c); return y + s;
  case 2: gc = 2; y = g(c); return y + s;
  case 3: if (c) JMPL(L1); gc = 9; return 4;
  case 4: gc = 8; return 5;
  }
  return 0;
}
```

`f(3, 1)` then print `gc`: tcc -O0 and the hosts `gc` = 1. tcc -O1, -O2, -Os: `gc` = 3 (the return value is the same, only the store differs).
After `region_merge`: case 2 is `JMP to 4` and case 1's store reads `P0` (the selector) instead of `#1`.
`TCC_DISABLE_PASS=region_merge` removes it; with `goto L1` instead of the asm goto the pass leaves the bodies alone.
Pass `region_merge`, function `tcc_ir_region_merge` (source/ir/cross_jump.c): case values computed at lines 1607-1648, acceptance in `rm_case_accept`
(lines 1322-1385; its own interior-target test at 1342-1355 has the same blind spot for an `asm goto` into the middle of the kept body).
Not a known bug.

## Root cause

Line 1646: `if (st.jrefs[i] || !rm_no_fallthrough(ir, i)) st.caseval[i] = RM_MULTI;` knows two other ways in. A third, `asm goto`, leaves
`caseval[i]` as the case value although the instruction is a jump target with no counted reference.

Missing condition: a case entry that is a jump target with no counted reference (`is_jump_target && !jrefs && trefs == the table references`)
has an entry from outside the dispatch; its case value is not known.

## Regression lock

None.

## Likely fix

Count the `asm goto` labels as jump references in the counting loop (1601-1606), so that `jrefs` sees them and both `caseval` (line 1646) and the
interior tests (`rm_match`, `rm_case_accept`) refuse. Without that list, set `caseval[i] = RM_MULTI` for every instruction with `is_jump_target`
that is not a switch-table target, and refuse interior instructions with `is_jump_target` and `jrefs == 0`.

**Fix complexity:** S
