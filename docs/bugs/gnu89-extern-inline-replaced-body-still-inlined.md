# A gnu89 `extern inline` body that a later definition replaced is still inlined at -O1 and up

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-11 (Sonnet review of `patch_type`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
With `-fgnu89-inline`, `extern inline int f(){...}` followed by a plain definition of `f` is accepted (patch_type,
attr_merge.c:386-387: the first definition was rewritten to an inline-only static inline, and the later real
definition replaces it). Calls after the second definition must run the second body; gcc and clang
(`-fgnu89-inline`, -O0 and -O2) and tcc -O0 do. At -O1, -O2 and -Os tcc's front-end auto-inliner replays the first
body at the call site.

## Reproducer
`out/e1.c` (`// flags: -fgnu89-inline`; the program hides the first definition from the hosts with
`#ifdef __TINYC__`, the two-definition form below was checked on gcc and clang directly):
```c
#include <stdio.h>
extern inline int f(int x) { return x + 1; }
int f(int x) { return x + 100; }
__attribute__((noinline)) int call(int x) { return f(x); }
int main(void) { printf("%d\n", call(1)); return 0; }
```

| compiler | output |
|---|---|
| gcc / clang -fgnu89-inline -O0, -O2 | `101` |
| tcc -O0 | `101` |
| tcc -O1, -O2, -Os | `2` |
| tcc -O1 -fno-inline-small-functions | `101` |
| tcc -O1, every `inline:*` knob in TCC_DISABLE_PASS | `2` |

At -O1 `f` itself is emitted with the second body (`adds r0, #100`) while `call` is `adds r0, #1; bx lr`.

## Root cause
Pass: none (front-end token-replay auto-inline at the call site, source/frontend/gen/builtin/call.c:2563/2704-2750,
gated by opt_inline_small; `-fno-inline-small-functions` gives the right output).
The first definition, rewritten to static inline (decl.c:2627-2631), is registered as an `InlineFunc` for the symbol
`f` in `tcc_state->inline_fns`. patch_type (attr_merge.c:386-387, 451-458) clears VT_STATIC|VT_INLINE and gives the
symbol the new type when the real definition arrives, but nothing drops or replaces that `InlineFunc`;
`inline_fn_lookup` (inline/emit.c:602-633) keeps the first entry registered for a symbol, so the call site still finds
and replays the old body. (That the stale entry is the one found, and not a new one registered for the second body,
is read from the source, not traced.)
Missing condition: when a rewritten extern-inline definition is replaced, its `InlineFunc` (and the symbol's
auto-inline flag) must be removed or superseded by the new definition's.

## Regression lock
none

## Likely fix
In patch_type's `old_rewritten_extern_inline && !new_rewritten_extern_inline` branch (or where the new body is
parsed), detach the old `InlineFunc` from `sym` (set its `sym` to NULL and invalidate the `inline_fn_by_tok` slot),
and clear `func_auto_inline` so only the new definition can register a replay body.

**Fix complexity:** S
