# A yasc `alias` whose target is a token alias (argument list or static target) links to an undefined symbol

**Status:** open · **Severity:** correctness (rejects valid code: link fails) · **Found:** 2026-12-08 (Sonnet review of `yasc_alias_decl`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`alias B = A;` where `A` is itself an alias kept in the token table (it has an argument list, or its target is
`static`) makes `B` share the symbol named `A`. No such symbol is ever emitted, so the link fails with
`undefined symbol 'A'`. An alias of a symbol-sharing alias (`out/asm.c`, `one` -> `real` with an asm label) works.

## Reproducer
`out/chain.c`:
```c
// expect: 7
#pragma yasc
#include <stdio.h>

__attribute__((noinline)) int sub(int a, int b) { return a - b; }
alias int rsub(int a, int b) = sub(b, a);
alias int rsub2(int a, int b) = rsub;
int main(void) { printf("%d\n", rsub2(3, 10)); return 0; }
```
`out/chainst.c`: `static int twice(int)`, `alias int dbl(int a) = twice; alias int dbl2(int a) = dbl;`, `dbl2(21)`.

| program | expected | tcc -O0 | tcc -O1 |
|---|---|---|---|
| chain.c | `7` | `tcc: error: undefined symbol 'rsub'` | same |
| chainst.c | `42` | `tcc: error: undefined symbol 'dbl'` | same |

Judge verdict: `error` for both.

## Root cause
Pass: none (front end). `source/frontend/gen/decl/module.c:yasc_alias_decl`: `s = sym_find(target)` (line 2864)
finds the function symbol declared for the token alias `rsub`/`dbl`; it is a non-static `VT_FUNC`, so with no
argument list on the new alias the branch at 2907-2911 sets `ad->asm_label = s->asm_label ? s->asm_label : target`,
i.e. the name `rsub`. The token alias owns no body and no asm label (its uses are rewritten by `yasc_tok_alias_use`),
so the shared name stays undefined. (Read from the code and matched by the linker message; not traced in a debugger.)

Missing condition: before sharing the target's symbol, the target must not itself be a token alias
(`yasc_tok_alias_find(target) < 0`).

## Regression lock
none

## Likely fix
In `yasc_alias_decl`, when `yasc_tok_alias_find(target) >= 0`, resolve through the token alias: make the new alias
a token alias with the composed target/map (or simply the same target, map and casts when the new alias has no
argument list of its own).

**Fix complexity:** S
