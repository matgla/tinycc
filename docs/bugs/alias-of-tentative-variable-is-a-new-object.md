# `alias` of a tentatively defined variable makes a second object

**Status:** ready to verify · **Severity:** correctness (wrong code at every level, -O0 included) · **Found:** 2026-12-03 (verifying the card of `tcc_ir_opt_global_sl_fwd__timed`) · **Reported by:** claude-opus-5-5

## Summary

With `int g;` the alias `a` is emitted as a common symbol of its own. With `int g = 3;` it names `g`.

## Reproducer

```c
#include <stdio.h>
#define NI __attribute__((noinline))
int g; extern int a __attribute__((alias("g")));
NI void f(int x){ a = x; }
int main(void){ f(5); printf("%d\n", g); return 0; }
```

gcc and clang (-O0 and -O2) print `5`; tcc prints `0` at -O0, -O1, -O2 and -Os. The symbol table of a similar file
(`int g; extern int a __attribute__((alias("g")));`, both used):

```
00000000     4 OBJECT  GLOBAL DEFAULT    4 g
00000004     4 OBJECT  GLOBAL DEFAULT  COM a
```

## Root cause

Not traced to a line. `apply_alias_attribute` / `resolve_alias_symbol` (`source/frontend/gen/sym/attr_merge.c`) read `st_shndx` of the
target while the target may still be a tentative definition; `a` ends in COMMON, with no diagnostic.

Missing condition: the alias is resolved after the target has its final section.

## Regression lock

`tests/ir_tests/1007_alias_of_tentative_global.c`.

## Likely fix

Queue the alias while the target is tentative, and resolve it once the target is placed. Not verified.

**Fix complexity:** M (estimate by GLM-5.4 from the report and the code it names: resolve_alias_symbol in attr_merge.c accepts a COMMON target; it must queue it and resolve_pending_aliases needs a way to give the tentative target a final section before copying it, which touches the tentative-definition path.)

## Fix (ready to verify)

- Problem: `resolve_alias_symbol` (`source/frontend/gen/sym/attr_merge.c`) accepted a target whose ELF entry was still
  `SHN_COMMON`. A tentative definition waits in COMMON until `finalize_tentative_definitions` gives it a section, so
  `put_extern_sym2` copied COMMON into the alias — `st_shndx = SHN_COMMON`, `st_value` = the target's *alignment* —
  making the alias a common symbol of its own: a second object, with no diagnostic. It needed no new path in the
  tentative-definition code: `tcc_end_unit` already runs `finalize_tentative_definitions` (line 294) before
  `resolve_pending_aliases` (line 396).
- Change: `resolve_alias_symbol` treats a `SHN_COMMON` target like an undefined one, so `apply_alias_attribute` queues
  the alias (`queue_alias_symbol`) and the end-of-TU resolution copies the target's final section, value and size.
  An alias of an already placed target still resolves at its declaration; the queue and its two guards
  (`mark_pending_alias_targets_used`, `is_pending_alias_target`) carry the new entries.
- Test: tests/ir_tests/1007_alias_of_tentative_global.c (fails on the unfixed compiler at -O0, -O1, -O2 and -Os, base
  line 1 `0 5` against `5 5`; passes on the fixed one at all four). Besides the reproducer it locks the reverse
  direction (write to the target, read through the alias), an alias declared *before* the tentative definition, a
  tentative definition initialized further down the file, a tentative array, and aliases of already defined objects
  declared after and before the definition.
- Code size: finish.py — -O1 7289802 -> 7289802 (+0), -O2 6214502 -> 6214502 (+0), -Os 6053738 -> 6053738 (+0);
  smaller 0, bigger 0, no function grew.
- Not covered:
  - `static` aliases: `static int s; static int s_alias __attribute__((alias("s")));` now emits one object (its symbol
    table entry is `s`'s), but a read of `s` after a store through `s_alias` is still folded to `s`'s initialiser at
    -O1 up — already reported in [global-init-ignores-alias-symbol.md](global-init-ignores-alias-symbol.md), the same
    family as global_sl_fwd / licm / copy_source_load_fwd. That is why the test's write-and-read cases name objects no
    pass may fold (file-scope, not `static`).
  - `-fcommon`: a non-static tentative target stays in COMMON, so the alias now ends in the existing error `'a'
    aliased to undefined symbol 'g'` instead of silently becoming a second object. An alias of a common symbol cannot be
    emitted; gcc refuses the same program (`Error: 'a' can't be equated to common symbol 'g'`).
