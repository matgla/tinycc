# A called-once static function loses its `section` attribute when its standalone copy is emitted

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `gen_deferred_function_bodies`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The called-once path moves the DeferredFunc into an InlineFunc and does not carry `d->section`. If a reference the
token scan did not count survives (here the address taken inside a `static inline` body), the function is emitted
from the InlineFunc into `.text` instead of the named section. A RAM function or a linker-collected section silently
ends up in the wrong place.

## Reproducer
Object form (out/sectn.c, `armv8m-tcc -std=gnu11 -c`, then `objdump -t`):
```c
static __attribute__((section(".ramfunc"))) int helper(int x) { return x + 7; }
typedef int (*F)(int);
static inline F get(void) { return helper; }
int run(int a) { return helper(a); }
int q(int a) { return get()(a); }
```

| | `helper` is in |
|---|---|
| tcc -O0 | `.ramfunc` |
| tcc -O2 | `.text` |
| tcc -O2 -fno-inline-functions-called-once | `.ramfunc` |
| tcc -O2, a second call to `helper` added | `.ramfunc` |

Runtime form: out/secthit2.c (judge verdict `hit`). `helper` and `anchor` share section `.text.zz`, with padding
functions around them; the program prints whether their addresses are within 256 bytes.

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `24` `1` |
| tcc -O0 | `24` `1` |
| tcc -O1, -O2, -Os | `24` `0` |

## Root cause
Pass: inline-functions-called-once (option `-fno-inline-functions-called-once` fixes it).
- source/frontend/gen/inline/emit.c:1688-1690 (`once_ok`) does not test `d->section`, and 1720-1732 builds the
  InlineFunc without it. `define_deferred_function` (the path taken with two calls) keeps the section.
Missing condition: a function with an explicit section must keep it, or not be turned into a deferred inline body.

## Regression lock
none

## Likely fix
Add `!d->section` to `once_ok` (gives up inlining such functions), or carry the section in InlineFunc and apply it in
`gen_inline_functions`.

**Fix complexity:** S
