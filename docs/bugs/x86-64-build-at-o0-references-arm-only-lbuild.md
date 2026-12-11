# x86_64-tcc does not link when built at -O0: fp2.c calls `lbuild`, which a 64-bit target does not compile

**Status:** open · **Severity:** build (x86_64-tcc at -O0) · **Found:** 2026-12-08 (instrumented x86_64 build for the review judge) · **Reported by:** claude-opus-5-5

## Summary
`make x86_64-tcc CPPFLAGS="-O0"` (as `scripts/coverage_opt.py`'s instrumented build does) fails at the link:
`frontend_gen_builtin.c: undefined reference to 'lbuild'`. At -O2 gcc drops the dead call and the link succeeds.

## Reproducer
```
make x86_64-tcc -j8 CPPFLAGS="-O0 --coverage" LDFLAGS=--coverage
```
`/usr/bin/ld: x86_64-source/unity/frontend_gen_builtin.o: in function ...: undefined reference to 'lbuild'`.

## Root cause
Found by reading. `source/frontend/gen/value/longlong.c:222-330` defines `lbuild` only under `#if PTR_SIZE == 4`.
`source/frontend/gen/builtin/fp2.c:215` calls it unconditionally inside `if (bswap64_from_small)`; the flag is set only
under `#if PTR_SIZE == 4` (fp2.c:197-200), so on x86_64 the branch is dead but still compiled.
Missing case: the call is not guarded by the same `#if PTR_SIZE == 4` as the definition.

## Regression lock
none (the review judge builds the instrumented x86_64-tcc with -Og to step around it: review_pipeline.X86_CFLAGS).

## Likely fix
Put the `bswap64_from_small` branch of fp2.c under `#if PTR_SIZE == 4`.

**Fix complexity:** S
