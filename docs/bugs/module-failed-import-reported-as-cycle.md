# A failed `import` makes every later import of that module an "import cycle"

**Status:** open · **Severity:** diagnostics (a false, misleading error after a real one; no wrong code) · **Found:**
2026-12-04 (bench `optdiff.py` run that read stale `tests/ir_tests/*.ymi`) · **Reported by:** claude-opus-5-5

## Summary

When `import m;` fails (module not found, damaged interface, or an interface of another format version), every later
`import m` in the same unit reports a cycle that does not exist:

```
a.c:2: error: module 'm' not found: compile it first (...)
a.c:3: error: modules import each other: 'm' imports 'm' ('m' is still being imported): no module of this cycle can
be compiled first; break one of these imports
```

The first error is right. The second error sends the reader looking for an import cycle (or a module that imports
itself) that is not there. In the case that found it, `tests/ir_tests/yasc_module_main.c` imports `geom` three times
(`import shapes;` brings it in, then `import geom *;` and `import geom as g;`). With stale interfaces on the `-I` path
the compiler reported "'geom' imports 'geom'".

## Reproducer

```sh
printf '#pragma yasc\nimport m;\nimport m;\nint main(void) { return 0; }\n' > a.c
armv8m-tcc -I. -c a.c -o a.o                       # no m.ymi anywhere: missing module
printf 'not an interface' > m.ymi; armv8m-tcc -I. -c a.c -o a.o   # damaged interface
printf 'YMI1\x02\x00\x00\x00x' > m.ymi; armv8m-tcc -I. -c a.c -o a.o   # other format version
```

All three print the false cycle error for line 3. The bug is on the shared tree at e2b9441c27 and on the bench base of
batch q7.

## Cause (from reading the code, not yet confirmed by a fix)

`yasc_import()` in `source/frontend/gen/decl/module.c` marks the module `'L'` (`yasc_import_mark(name, 'L')`) and
pushes it on the import chain (`yasc_chain_push`) before it looks at the interface. Only the success path at the end
marks it `'D'` and calls `yasc_chain_pop()`. Each error path (`module '%s' not found`, `cannot read the module
interface`, `yr_bad`, `has another interface format version`, ...) leaves through `tcc_error`, and parsing goes on to
the next error. The held frame is freed by `yasc_import_frame_drop()`, which neither clears the `'L'` mark nor pops
the chain. The next `import m` then finds `'L'` in `yasc_import_state()` and reports a cycle.

Something to check while fixing it: a stale chain entry may also show up in the text of a later *real* cycle
(`yasc_cycle_text`), for example an extra "'m' imports ..." edge.

## Likely fix

On the error unwind, undo what was done before the error: drop the `'L'` mark and pop the chain entry. This could go
in `yasc_import_frame_drop()`, if the frame records the name and that it pushed. A later import should then either
report the original error again or, better, be silent, because the unit already has an error for that module. One way
to get that: a separate state, for example `'F'` (failed), that `yasc_import_state()` treats as "already reported".

## Regression lock

None. Suggested: a `tests2`-style or pytest compile test that has two `import m;` of a missing module and expects
exactly one error message.

**Fix complexity:** S (estimate by claude-opus-5-5)
