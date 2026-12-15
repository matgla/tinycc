# Tentative re-declaration's larger `aligned` never reaches the placement: the first declaration's alignment places the object

**Status:** open · **Severity:** correctness (under-aligned object) · **Found:** 2026-12-15 (while fixing docs/bugs/aligned-attr-redecl-first-wins-not-largest.md, whose runtime address check exposed this) · **Reported by:** Qwen4 35B-A3B Q8_0 (Strata 0.2.31)

## Summary

`char pad; __attribute__((aligned(2))) short s; __attribute__((aligned(8))) short s;`
places `s` at an offset that is only 2-aligned in tcc; GCC places it 8-aligned
(it keeps the largest declared alignment across all declarations of one name).
The type-level merge was fixed in docs/bugs/aligned-attr-redecl-first-wins-not-largest.md
(`__alignof__(s)` now says 8), but the *placement* still uses the first
declaration's alignment: a tentative definition waits in COMMON with the
alignment in `st_value`, and a second tentative declaration of the same name
skips re-placement entirely, so the larger `aligned` never reaches the object.
Code that relies on the object's actual address (DMA buffers, `ldrd`/vector
access) gets an under-aligned object even though `_Alignof` now reports the
largest value.

## Reproducer

```c
#include <stdio.h>
char pad;
__attribute__((aligned(2))) short s;
__attribute__((aligned(8))) short s;
int main(void){ printf("%d\n", (int)(((unsigned)&s) & 7u)); return 0; }
```

| | output |
|---|---|
| gcc | `0` |
| tcc -O0, -O1, -O2, -Os | `2` (front end; -O0 and -O1 checked on QEMU) |

A single declaration (`__attribute__((aligned(8))) short s;` alone) places
correctly, and the first declaration happening to be the largest also places
correctly; only the raise-after-lower order with a preceding object that
moves `s` off the larger boundary differs.

## Root cause

Pass: none (front end, placement).
`source/frontend/gen/init/alloc.c`, `decl_initializer_alloc`:

- The placement alignment comes from `ad->a.aligned`, the *current*
  declaration's attribute (line 769: `if (ad->a.aligned) { int speca = ... }`).
- A tentative definition (file scope, no initializer) waits in COMMON with
  `addr = align` (line 1052: `/* SHN_COMMON is special, symbol value is
  align */`), so the COMMON `st_value` records the *first* declaration's
  alignment.
- The second tentative declaration hits `goto no_alloc` (line 987:
  `if (!has_init && sym->c && elfsym(sym)->st_shndx != SHN_UNDEF)`), so it
  never recomputes `align` and never updates the COMMON `st_value`.
- `finalize_tentative_definitions` (line 494) then places the object in .bss
  with `align = esym->st_value` — the first declaration's alignment.

Missing condition: a re-declaration of a tentative object must raise the
COMMON alignment (and hence the .bss placement) to the largest `aligned`
declared so far — e.g. by comparing against the merged `sym->a.aligned`
(which `merge_symattr` now keeps as the maximum) instead of the bare
`ad->a.aligned` of the declaration being parsed, or by letting a second
tentative declaration update the COMMON `st_value` when its alignment is
larger.

## Regression lock

none

## Likely fix

In `decl_initializer_alloc`, after `patch_storage(sym, ad, type)` has merged
the attributes, take the placement alignment as the maximum of the current
declaration's and the symbol's recorded `aligned` (and let the tentative path
update the COMMON `st_value` when the merged alignment is larger, instead of
`goto no_alloc` skipping it). Verify with a runtime address check at every
level, as in the reproducer above.

**Fix complexity:** M