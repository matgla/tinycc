# region_merge removes a copy that an `asm goto` jumps into the middle of

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of `tcc_ir_region_merge`) · **Reported by:** Claude Sonnet 5.5 (high, found), Claude Opus 5.5 (judged `hit` 2026-12-04)

## Summary

`rm_match` requires that every jump target inside the copy being removed is reached only by jumps from inside that copy (a count of
`JUMP`/`JUMPIF` references and of switch-table references). An `asm goto` label is neither, so a label in the middle of a case body
that only an `asm goto` elsewhere names passes the test. The body is replaced by a jump to an identical earlier body, its instructions
become NOPs, and the `asm goto` lands on a NOP and runs on into whatever follows. Wrong code at -O1, -O2, -Os.

## Reproducer

Program: `b1.c` (in the review directory). Core:

```c
#define JMPL(l) asm goto("b %l0" : : : : l)       /* "jmp %l0" on the hosts */
__attribute__((noinline)) int f(int s, int c)
{
  switch (s) {
  case 1: gc = c; g(c); gv += 1; gv += 2; return gv + 10;
  case 2: gc = c; g(c);
  L2: gv += 1; gv += 2; return gv + 10;
  case 3: if (c) JMPL(L2); gc = 9; return 4;
  case 4: gc = 8; return 5;
  }
  return 0;
}
```

`f(3, 1)` with `gv = 0` before: tcc -O0 and the hosts return 13, `gv` = 3. tcc -O1, -O2, -Os: returns 3, `gv` = 0 (the asm goto lands on a NOP
and control runs on into the code that follows, not into the rest of the case body). After `region_merge` the case 2 body is `JMP to 4` followed by NOPs, the label is among them.
`TCC_DISABLE_PASS=region_merge` removes the fault. The same program with `goto L2` in place of the asm goto is not merged (the guard works for jumps).
Pass `region_merge`, function `tcc_ir_region_merge` (source/ir/cross_jump.c), the check in `rm_match` at lines 1451-1467.
Not a known bug; same family as the asm-goto reports for other passes (e.g. `bounds-iv-ignores-asm-goto-entry.md`) but another pass.

## Root cause

`rm_match` line 1456: `if (!st->jrefs[t]) continue;` treats an interior instruction with no counted reference as not a target. A
label whose only references are `asm goto` edges has `is_jump_target` set and `jrefs[t] == 0` and `trefs[t] == 0`.

Missing condition: an interior instruction of the removed copy that is a jump target (`is_jump_target`) but has no counted reference
has an entry the pass does not see.

## Regression lock

None.

## Likely fix

In `rm_match`'s inner-target loop: `if (!st->jrefs[t]) { if (ir->compact_instructions[t].is_jump_target) return 0; continue; }`
(and the same for A's interior in `rm_case_accept`, see `region-merge-asm-goto-enters-case-copy.md`).

**Fix complexity:** S
