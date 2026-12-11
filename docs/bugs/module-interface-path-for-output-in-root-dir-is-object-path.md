# yasc module: with `-o /name.o` (an output in the root directory) the module interface path becomes the object file's own path; no `.ymi` is written

**Status:** open · **Severity:** correctness (wrong output file) · **Found:** 2026-12-11 (Sonnet review of `yasc_ymi_path`) · **Reported by:** Sonnet 5.5 (Claude Code) (review), claude-opus-5-5 (program, verification)

## Summary
`yasc_ymi_path` (source/frontend/gen/decl/module.c) puts a module's `.ymi` next to the `-o` file when no module dir
is given: it copies the directory part of `s1->outfile` with `cstr_cat(&cs, outfile, basename - outfile - 1)`. For an
output directly in the root directory (`-o /mm.o`) that length is 0, and `cstr_cat` reads a length `<= 0` as
"strlen + 1 + len": it appends the whole `"/mm.o"` and its NUL. The rest (`/mm.ymi`) lands after the NUL, so the
`tcc_strdup` result is `"/mm.o"`: the interface goes to the object file's path (then replaced by the object, inferred) and no `/mm.ymi` exists.

## Reproducer
```c
#pragma yasc
module mm;
export public { int twice(int x); }
int twice(int x) { return 2 * x; }
```

Run in a bubblewrap root that is a writable scratch directory (`bwrap --bind $D/root / --ro-bind /usr /usr ...`),
with `armv8m-tcc -mcpu=cortex-m33 -mthumb -mfloat-abi=soft -c mm.c -o OUT` and no `-fmodule-dir`:

| OUT | files written | expected |
|---|---|---|
| `/sub/mm.o` (control) | `/sub/mm.o`, `/sub/mm.ymi` | same |
| `/mm.o` | `/mm.o` only (ELF object) | `/mm.o`, `/mm.ymi` |

Exit code 0 in both cases; nothing is said.

## Root cause
Pass: none (front end, module interface output).
source/frontend/gen/decl/module.c:5231-5232: `cstr_cat(&cs, s1->outfile, tcc_basename(s1->outfile) - s1->outfile - 1)`
with a result of 0 for `"/mm.o"`; source/frontend/tccpp.c:1130-1131 (`cstr_cat`): `if (len <= 0) len = strlen(str) + 1 + len;`
copies the whole string with its NUL. That the `.ymi` is first written to `/mm.o` and then replaced by the object is
inferred from the path (the caller at module.c:5474 writes the interface; the object comes later).
Missing condition: an empty directory part (the root) must append nothing (or `/`), not fall into `cstr_cat`'s
"length <= 0 means the whole string" rule.

## Regression lock
none

## Likely fix
Compute `int len = tcc_basename(s1->outfile) - s1->outfile - 1;` and append only when `len > 0` (the `'/'` added next
gives `/mm.ymi` for the root), or use `cstr_ccat` of each byte / a positive length.

**Fix complexity:** S
