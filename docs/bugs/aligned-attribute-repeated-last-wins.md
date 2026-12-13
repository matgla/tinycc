# Repeated `aligned` attributes: the last one wins instead of the largest

**Status:** ready to verify · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `parse_attribute`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`__attribute__((aligned(16), aligned(4)))` on a variable gives alignment 4 in tcc; GCC and Clang keep the largest
(16). Code that relies on the declared alignment (DMA buffers, `ldrd`/vector access, `_Alignof`) gets an
under-aligned object.

## Reproducer
```c
#include <stdio.h>
__attribute__((aligned(16), aligned(4))) char v;
int main(void) { printf("%d\n", (int)__alignof__(v)); return 0; }
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `16` |
| tcc -O0, -O1, -O2, -Os | `4` |

## Root cause
Pass: none (front end).
source/frontend/gen/decl/attribute.c:736 (`parse_attribute`, case TOK_ALIGNED1/2): `ad->a.aligned = exact_log2p1(n);`
overwrites any alignment recorded earlier in the same or a previous attribute list.
Missing condition: on a declaration a later `aligned(n)` may only raise the recorded alignment (keep the maximum).
(Whether `attr_merge.c` has the same overwrite when the attributes come from two declarations was not checked.)

## Regression lock
none

## Likely fix
`int a = exact_log2p1(n); if (a > ad->a.aligned) ad->a.aligned = a;` (typedefs may lower alignment in GCC only with
a single attribute; keep that case if it is supported).

**Fix complexity:** S

## Fix (ready to verify)

- Problem: `parse_attribute` (source/frontend/gen/decl/attribute.c, case TOK_ALIGNED1/2) stored every
  `aligned(n)` with a plain assignment, so a repeated attribute (in one or two lists) replaced the recorded
  alignment instead of keeping the largest; `__attribute__((aligned(16), aligned(4)))` gave 4.
- Change: the attribute now computes `a = exact_log2p1(n)`, keeps the range check against `a` itself (as before,
  the check must not see an earlier, larger value), and stores `a` only when `a > ad->a.aligned`. No typedef
  lowering exists in tcc (nothing ever lowers an alignment), so the report's typedef exception has no case here.
- Test: tests/ir_tests/1007_aligned_repeated_last_wins.c — the report's reproducer plus raising order, single
  attributes, two attribute lists and an aligned struct member; fails on the unfixed compiler at -O0, -O1, -O2 and
  -Os (basecheck: `4 16 8 4 4` vs expected `16 16 8 4 16`), passes at all four on the fixed compiler.
- Code size: finish.py — -O1 7289802 -> 7289802 (+0), -O2 6214502 -> 6214502 (+0), -Os 6053738 -> 6053738 (+0);
  no function grew (the one "new" function is the new test file's own).
- Not covered: (1) the merge across two declarations (`merge_symattr`, source/frontend/gen/sym/attr_merge.c:29)
  keeps the first recorded alignment instead of the largest — the report flagged this as unchecked; confirmed it is
  the same defect (`aligned(4)` then `aligned(32)` on one name gives 4, gcc 32) and filed it as
  docs/bugs/aligned-attr-redecl-first-wins-not-largest.md, not fixed here. (2) Several `_Alignas` on one
  declaration, last-wins and `_Alignas(0)` clearing: already reported,
  docs/bugs/alignas-last-specifier-wins-not-strictest.md. Note the reverse direction, an `aligned` attribute after
  a larger `_Alignas` (`_Alignas(16) __attribute__((aligned(4)))`), now keeps 16 through this fix.
