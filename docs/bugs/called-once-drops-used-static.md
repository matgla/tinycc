# A `static __attribute__((used))` function with one call is inlined and never emitted

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `gen_deferred_function_bodies`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`used` says the function must be emitted even when nothing visible refers to it. The called-once path of
`gen_deferred_function_bodies` turns a static function with exactly one call into a deferred inline body, which
`gen_inline_functions` emits only if a reference survives. A reference from assembly (or from another unit through an
asm alias) is then left without a definition.

## Reproducer
```c
#include <stdio.h>
static __attribute__((used)) int helper(int x) { return x + 7; }
extern int by_asm_name(int);
__asm__(".global by_asm_name\n.set by_asm_name, helper\n");
__attribute__((noinline)) int run(int a) { return helper(a); }
int main(void) { printf("%d\n", run(1)); printf("%d\n", by_asm_name(2)); return 0; }
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `8` `9` |
| tcc -O0 | `8` `9` |
| tcc -O1, -O2, -Os | `8` (the call through `by_asm_name` fails) |

Judge verdict `hit` (out/used.c). Object check (`static used helper` plus one caller, `objdump -t`): `helper` is present
at -O0, absent at -O1 and -O2, present at -O1 with `-fno-inline-functions-called-once`, and present at -O2 with two
callers.

## Root cause
Pass: inline-functions-called-once (option `-fno-inline-functions-called-once` fixes it).
- source/frontend/gen/inline/emit.c:1688-1690 (`once_ok`) and `called_once_body_ok`: `sym->a.used` is not tested.
- The unused-static pruning in the same file roots `a.used` (emit.c:975), so the two paths disagree.
Missing condition: a function marked `used` must not become an emit-on-reference inline body.

## Regression lock
none

## Likely fix
Add `!sym->a.used` to `once_ok` (and to the `call_sites` few-callers condition at 1685-1687 for the same reason), or
mark the InlineFunc so `gen_inline_functions` always emits it.

**Fix complexity:** S
