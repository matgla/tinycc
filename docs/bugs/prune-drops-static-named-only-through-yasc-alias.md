# A static function named only through a yasc token alias or constexpr function is dropped at -O1 and up

**Status:** open · **Severity:** correctness (rejects valid code) · **Found:** 2026-12-08 (Sonnet review of `yasc_tok_alias_add`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
An alias kept in the token table (static target, argument list) and a `constexpr` function are expanded when a body is
parsed. `prune_unused_statics` decides liveness from the saved body tokens, which hold the alias's name and not its
target. The static target is dropped, the generated call still names it, and the link fails.

## Reproducer
`out/g.c`, -O1, -O2, -Os:
```c
// expect: 7
extern int printf(const char *, ...);
#pragma yasc
static int sub(int a, int b) { return a - b; }
alias int f(int a, int b) = sub;
int main(void) { printf("%d\n", f(10, 3)); return 0; }
```
`out/j.c` is the constexpr form: `constexpr int f(int a) { return sub(a, 3); }` and `f(10)`.
`out/d.c` is the argument-list form (`= sub(b, a)`).

| | output |
|---|---|
| stated output, tcc -O0 | `7` |
| tcc -O1 / -O2 / -Os | compile error (judge: `hit`); `nm` of `j.o` shows `U sub` |
| `out/i.c` (`g.c` with `-fno-drop-unused-statics`) | `7` at all levels |
| `out/f.c` (calls `sub` directly) | no difference |

## Root cause
`source/frontend/gen/inline/emit.c`: `prune_unused_statics` (line 955), the walk over `node_toks`, follows only the
identifiers written in a body. It does not look through `yasc_tok_alias_target` or a constexpr function's body tokens.
Pass: none by TCC_DISABLE_PASS; the option `-fdrop-unused-statics` (on at -O1 and up), off with
`-fno-drop-unused-statics` (`out/i.c`). Verified: `nm` of `g.o`, `j.o`, `d.o` at -O1 shows `U sub`, at -O0 `t sub`.

**Missing condition:** a body that mentions a token alias or a constexpr function also mentions everything that name
expands to.

## Regression lock
None known.

## Likely fix
In the walk, when a token is a table alias, also mark its target; for a constexpr function, walk its `body` tokens
(recursively). Alternatively set `a.used` on a static target when the alias is declared, which is simpler but keeps
unused targets.

**Fix complexity:** S

## Second way


**Status:** open · **Severity:** correctness (rejects valid code: link fails) · **Found:** 2026-12-08 (Sonnet review of `yasc_tok_alias_use`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

A `static` function whose only mention is an alias use is never emitted; the object keeps an undefined `sub`.

## Reproducer

`out/dropped.c`, `-O1`, `-O2`, `-Os`:

```c
#pragma yasc
#include <stdio.h>
static int sub(int a, int b) { return a * 10 + b; }
alias int rsub(int a, int b) = sub(b, a);
__attribute__((noinline)) int run(int x) { return rsub(x, 2); }
int main(void) { printf("%d\n", run(1)); return 0; }
```

| level | result |
|---|---|
| -O0 | `21` |
| -O1, -O2, -Os | link error (`*UND* sub`, `R_ARM_THM_JUMP24 sub` in the object) |
| -O1 `-fno-drop-unused-statics` | `sub` defined (`t sub` in `nm`) |

Judge: `hit` (compile error at -O1, -O2, -Os). `= sub;` (no argument list, verifier's st.c) fails the same way:
`nm` shows `U sub` at -O1/-O2/-Os and `t sub` at -O0 and with `-fno-drop-unused-statics`. The pack's out/lines.c,
out/lin_inl.c, out/one_inl.c (alias used inside a `static inline` caller) and out/trailing.c are `hit` for the same
reason.

## Root cause

Pass: none (front end, `-fdrop-unused-statics`). `source/frontend/gen/inline/emit.c:prune_unused_statics` (line 955) finds what a deferred body refers to from
its saved tokens. The body says `rsub`; the target `sub` appears only when `yasc_tok_alias_use` replays it, after the
liveness decision. `-fno-drop-unused-statics` makes `sub` reappear, so the pruning is the cause; the token walk is
read from the code, not traced.

Missing condition: a mention of a token alias in a saved body must count as a mention of its target (and, for a
constexpr function, of the names in its body).

## Regression lock

None.

## Likely fix

In the token walk of `prune_unused_statics`, follow an alias name to `yasc_tok_alias_target` (and walk `c->body` for
a constexpr function), or mark a static target `a.used` in `yasc_alias_decl`.

**Fix complexity:** S
