# An alias of a `static inline` function whose call sites were all inlined does not compile at -O1 and up

**Status:** open · **Severity:** correctness (rejects valid code) · **Found:** 2026-12-03 (review of `erase_section_range`) · **Reported by:** MiniMax-M4

## Summary

At -O1 and up every call site of a `static inline` function can be expanded, which leaves `sym->c` at 0.
`emit_inline_functions` emits a body only for an entry with `sym->c` set, so the function never gets a symbol of
its own. `resolve_pending_aliases` then finds no defined target and stops the compile. At -O0 the call is not
inlined, the body exists, and the alias resolves.

## Reproducer

`out/b4_alias_inline.c`, `-O1`, `-O2`, `-Os`:

```c
#include <stdio.h>
static int k = 5;
static inline int f(int x) { return x + k; }
int fa(int x) __attribute__((alias("f")));
__attribute__((noinline)) static int tail_a(int x) { return f(x) + fa(x) * 2; }
int main(void)
{
  printf("%d\n", tail_a(3));
  printf("%d\n", fa(4));
  return 0;
}
```

| level | output |
|---|---|
| hosts (clang ASan/UBSan, clang -O2, gcc -O2) | `24\n9\n` |
| tcc -O0 | `24\n9\n` |
| tcc -O1 / -O2 / -Os | compile error: `'fa' aliased to undefined symbol 'f'` |

## Root cause

`source/frontend/gen/inline/emit.c`: `emit_inline_functions` (line 443) tests `sym->c` at line 494 and emits
nothing otherwise. `is_pending_alias_target` (attr_merge.c:784) is consulted only in the deferred-body path
(emit.c:1681 and 1684), and `mark_pending_alias_targets_used` (attr_merge.c:758, called at emit.c:1046) only
sets `a.used`, which this test does not read. `resolve_alias_symbol`
(`source/frontend/gen/sym/attr_merge.c`:706-732) then takes `not_found` and reports the error at line 729.

**Missing condition:** a `static inline` function that a pending alias names must get a standalone body even when
every call site was inlined and `sym->c` is still 0.

## Regression lock

None known.

## Likely fix

In `emit_inline_functions`, emit the body also when `is_pending_alias_target(sym)` holds (line 494), or have
`mark_pending_alias_targets_used` force the body for such a target.

**Fix complexity:** S
