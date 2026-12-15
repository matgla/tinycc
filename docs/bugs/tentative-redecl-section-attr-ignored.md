# A tentative re-declaration's `__attribute__((section(...)))` is ignored: the object keeps the first declaration's section

**Status:** open · **Severity:** correctness (object in the wrong section) · **Found:** 2026-12-15 (while fixing docs/bugs/aligned-attr-tentative-redecl-placement-first-align.md, whose `goto no_alloc` sibling this is) · **Reported by:** Qwen4 35B-A3B Q8_0 (Strata 0.2.31)

## Summary

```c
short s;
__attribute__((section("mysec"))) short s;   /* re-declaration introduces the section */
```

places `s` in `mysec` with gcc, but tcc leaves the object in the section the
*first* declaration chose (COMMON, later .bss) and emits an empty `mysec`:
the `goto no_alloc` of a tentative re-declaration skips the whole placement
path, including `sec = ad->section`, so a section attribute that only a later
declaration of the name carries never reaches the object. (The reverse order —
section on the first declaration, plain re-declaration later — works, because
the first declaration places the object.)

## Reproducer

```c
char pad;
short s;
__attribute__((section("mysec"))) short s;
```

| | `readelf -s` says |
|---|---|
| gcc -O0/-O2 | `s` in `mysec` |
| tcc -O0, -O1, -O2, -Os (checked with -c) | `s` in `.bss`, `mysec` exists but is empty |

## Root cause

Pass: none (front end, placement).
`source/frontend/gen/init/alloc.c`, `decl_initializer_alloc`:

- The "several definitions of the same global variable" check
  (`if (!has_init && sym->c && elfsym(sym)->st_shndx != SHN_UNDEF) goto no_alloc`)
  jumps over the entire placement block, so `sec = ad->section` (and the
  section's writable-flag fixup) never runs for a re-declaration of a name
  that is already placed (or waiting in COMMON).
- A section attribute is a per-declaration attribute like `aligned`, and gcc
  merges it across all declarations of one name, so the re-declaration's
  section must win even though the first declaration already placed the
  object.

Missing condition: a tentative re-declaration whose `ad->section` differs
from the section the object waits in must move the object to (or at least
place it in) the declared section instead of `goto no_alloc`.

## Regression lock

none

## Likely fix

In `decl_initializer_alloc`, before the `goto no_alloc` of the tentative
re-declaration path, check whether `ad->section` names a section other than
the one the symbol's `ElfSym` currently lives in (COMMON included); if so,
place the object there (`put_extern_sym` with `section_add(ad->section,
size, align)`, raising the alignment to the merged `sym->a.aligned` as in
the aligned fix) instead of skipping. Note the reverse order already works
and must keep working. Verify with `readelf` (the section the symbol lands
in), not only runtime output.

**Fix complexity:** M