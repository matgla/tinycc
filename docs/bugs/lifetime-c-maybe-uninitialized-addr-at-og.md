# lifetime.c: gcc -Og warns `addr` may be used uninitialized, which stops an -Og build under -Werror

**Status:** open · **Severity:** build (gcc -Og -Werror) · **Found:** 2026-12-08 (instrumented x86_64 build for the review judge) · **Reported by:** claude-opus-5-5

## Summary
Building the compiler with `CPPFLAGS=-Og` fails: `source/ir/lifetime.c:14940: error: 'addr' may be used
uninitialized [-Werror=maybe-uninitialized]`. -O2 does not warn.

## Reproducer
```
make x86_64-tcc -j8 CPPFLAGS=-Og
```

## Root cause
Found by reading: `source/ir/lifetime.c` (around 14930-14945) assigns `addr` only on the two branches that set
`known`, and reads it after `if (!known || ...) continue;`. The read is safe (a false positive), but `addr` has no
initializer, and gcc -Og cannot prove the relation between `known` and `addr`.
Missing case: an initializer (`addr = 0`) where `addr` is declared.

## Regression lock
none (the review judge passes -Wno-error=maybe-uninitialized for its -Og x86_64 build: review_pipeline.X86_CFLAGS).

## Likely fix
Initialize `addr` at its declaration.

**Fix complexity:** S
