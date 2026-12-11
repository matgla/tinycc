# A `static inline` constructor or destructor never runs

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (review of `prune_unused_statics`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A `static inline` function with `__attribute__((constructor))` or `((destructor))` that nothing names is never emitted,
so it is not registered and does not run. This happens at every level, -O0 included.

## Reproducer
```c
#include <stdio.h>
static int g = 5;
static inline __attribute__((constructor)) void c(void) { g += 10; }
int main(void) { printf("%d\n", g); return 0; }
```

| | output |
|---|---|
| gcc, clang | `15` |
| tcc -O0 | `5` |

Destructor (`out/ictor3.c`): hosts print `5` and `dtor 5`, tcc -O0 prints only `5`. The -O1 object of the constructor
program has no `.init_array` and no symbol `c`.

## Root cause
The static inline body is emitted only on reference, and a constructor/destructor attribute does not count as one.
The emitting function is in `source/frontend/gen/inline/emit.c` (not reviewed here; inferred, since -O0 fails too).
`prune_unused_statics` has the same omission at line 997: the inline node's root test lacks the `func_ctor` /
`func_dtor` test that line 976 has for deferred functions.

Missing condition: a static inline function marked constructor or destructor must be emitted and be a root.

## Regression lock
none

## Likely fix
Treat the two attributes as a use where the inline body is saved or emitted, and add them to the root test at line 997.

**Fix complexity:** S
