# A yasc unit compiled after another in the same tcc run inherits its borrowing-struct table: plain structs rejected

**Status:** open · **Severity:** correctness (rejects valid code) · **Found:** 2026-12-08 (Sonnet review of `tccgen_finish`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification, report)

## Summary
`source/frontend/gen/decl/struct.c` keeps three per-unit tables in file statics: `struct_params` (borrowing struct
tag `Sym *` and its `borrows(...)` names, line 591), `field_borrows` (line 566) and `result_binds` (line 864). Nothing
frees them or resets their counts: `tccgen_finish` (source/frontend/gen/core/state.c:421) does not, and there is no
other `nb_struct_params = 0` in the tree. When one tcc process compiles several files, the next unit's tag Syms are
allocated at addresses freed from the previous unit; `yasc_struct_params` matches the stale entry by address and a
plain struct of the second file is taken for a borrowing one.

## Reproducer
Two yasc files compiled by one tcc process (the judge cannot run this: one unit per process).

```sh
{ echo '#pragma yasc'; for i in $(seq 0 599); do
    echo "struct s$i borrows(text) { const char *borrows(text) pos; int n; };"; done; } > a.c
{ echo '#pragma yasc'; for i in $(seq 0 1499); do
    echo "struct u$i { int x0, x1, x2, x3, x4, x5; } v$i;"; done
  echo 'int main(void) { return 0; }'; } > b.c
```
(`out/multi/a2.c` is a.c; `out/multi/b3_5.c` is b.c without `main`.)

| command | result |
|---|---|
| `armv8m-tcc -ccompat -fsyntax-only b.c` | clean |
| `armv8m-tcc -ccompat -fsyntax-only b.c a.c` | clean |
| `armv8m-tcc -ccompat -fsyntax-only a.c b.c` | `b.c:132: error: 'v130' outlives every call: write 'struct u130 borrows(static)'` (and on) |
| `armv8m-tcc -ccompat -c a.c b.c` | a.o written, b.c fails with the same errors |
| same, second file without `#pragma yasc` | clean (the check is yasc only) |

Smaller second files (`out/multi/b2.c`, `b3_0.c` to `b3_3.c`) compile clean: the error needs a tag Sym to land on an
address the first unit used for a borrowing tag.

## Root cause
Pass: none (front end state). The error is raised at source/frontend/gen/decl/decl.c:3152-3155
(`yasc_borrowing_struct(&type)`), which looks the tag up in `struct_params` by `Sym *` (struct.c:599-604). The
tables are filled at struct.c:937-940 and 1296-1300 and never emptied. That the stale entry matches by a reused
address is an inference from the order dependence and the size dependence above; `field_borrows` and `result_binds`
(keyed by `Sym *` and by token number, both of which restart per unit) were not shown to misbehave, by reading they
have the same lifetime defect.

Missing condition: per-unit tables keyed by `Sym *` or token number are emptied when the unit's Syms and tokens
are freed.

## Regression lock
none

## Likely fix
Add a `yasc_struct_tables_reset()` in struct.c that frees `struct_params`, `field_borrows` and `result_binds` and
zeroes their counts, and call it from `tccgen_finish` next to `yasc_tagged_free()`.

**Fix complexity:** S
