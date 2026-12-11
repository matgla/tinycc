# A body saved as tokens is compiled under the options of a later `#pragma comment(option)`

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of `gen_late_reopt_functions`, judged "hit") · **Reported by:** claude-sonnet-5-5

## Summary
From -O1 on, a function body is saved as tokens and compiled later: at the end of the file (a deferred body,
`gen_deferred_function_bodies` -> `define_deferred_function`), or right after the token past its closing brace was read
(`save_function_body` -> `skip_or_save_block`). `#pragma comment(option, "...")` runs `tcc_set_options` while the lexer
reads it (tccpp.c l.5033). A body is replayed with its `#pragma pack` (`d->pack` / `fn->pack`) but with the options in
force when it is replayed, not those where it stood. At -O0 the body is compiled at its place. So
`#pragma comment(option, "-fsigned-char")` before a function and `-funsigned-char` after it change the sign of plain
`char` in that function at -O1 and up.

## Reproducer
Both judged "hit" in `~/.cache/tinycc-review/son55/emit__gen_late_reopt_functions/out/`. No static is read, so
`gen_late_reopt_functions` does not run.

`k10.c` (a deferred body, the pragma later in the file):
```c
#include <stdio.h>
#ifdef __TINYC__
#pragma comment(option, "-fsigned-char")
#endif
__attribute__((noinline)) int f(int k) { char c = (char)(k + 100); return c; }
int after_f;
#ifdef __TINYC__
#pragma comment(option, "-funsigned-char")
#endif
int main(void) { printf("%d\n", f(100)); return 0; }
```
`k5.c` is an old-style definition `int f(k) int k; {...}` (never deferred) with the second pragma directly after the
closing brace: the look-ahead token after `}` runs the pragma before the body is compiled. `k9.c` (same, with
`int after_f;` between) is "same".

| level | output of k10.c and k5.c |
| --- | --- |
| clang (ASan, UBSan), clang -O2, gcc -O2, tcc -O0 | `-56` |
| tcc -O1, -O2, -Os | `200` |

## Root cause
source/frontend/gen/decl/decl.c: `define_deferred_function` (l.1860, pack restored by `pp_pack_enter`, no option state) and
`save_function_body` (l.1032, `pp_pack_snapshot` only; the next token is read before the body compiles).
Missing condition: the option state of the definition must be restored when a saved body is compiled.

## Regression lock
none.

## Likely fix
Same as `the second site below`: keep the semantic option fields in `DeferredFunc` / `InlineFunc`
beside `pack`, and set them around each replay; for the look-ahead case run the compile before reading the token after
`}`, or snapshot the options before it is read.

**Fix complexity:** M

## Second site: the late re-optimisation replay (same cause: the options are not saved with the tokens)

### Summary
`gen_late_reopt_functions` re-parses the saved tokens of a function after the whole file was read. It restores `yasc`,
the `#pragma pack` stack and the diagnostic anchor (emit.c l.358, 366-367), and nothing else. A
`#pragma comment(option, "...")` calls `tcc_set_options` at the point where it stands in the file (tccpp.c l.5033) and the
option stays set; a body first compiled at its definition under `-fsigned-char` is replayed under the state at the end of
the file (`-funsigned-char`). The first and the second code of one function then have different semantics. Here plain
`char` changes sign; `-fwrapv`, `-fno-strict-aliasing` and the other `options_f` flags are set the same way.

A function reaches the replay when `global_init_prop` found a read of a non-const static (`func_late_reopt`).
The same function without the static read is compiled once, under the right option (`k9.c`: `same`), and
`TCC_DISABLE_PASS=global_init` (no replay) turns `k8.c` to `same`.

### Reproducer
`~/.cache/tinycc-review/son55/emit__gen_late_reopt_functions/out/k8.c` (judge: "hit"; control `k9.c` without the static: "same"):
```c
#include <stdio.h>
#ifdef __TINYC__
#pragma comment(option, "-fsigned-char")
#endif
static int g = 1;
__attribute__((noinline)) int f(k) int k; { char c = (char)(k + 100 * g); return c; }
int after_f;
#ifdef __TINYC__
#pragma comment(option, "-funsigned-char")
#endif
int main(void) { printf("%d\n", f(100)); return 0; }
```
(`f` is an old-style definition so that it is not one of the bodies deferred to the end of the file; `int after_f;` keeps
the lexer's look-ahead token from running the second pragma before `f` is compiled.)

| level | output |
| --- | --- |
| clang (ASan, UBSan), clang -O2, gcc -O2, tcc -O0 | `-56` |
| tcc -O1, -O2, -Os | `200` |

At -O1 `f` is `add.w r1, r0, #100; uxtb r0, r1`; at -O0 it ends in `sxtb`.

### Root cause
source/frontend/gen/inline/emit.c: `gen_late_reopt_functions` l.356-372 (the replay through `begin_macro_kept` /
`gen_function`) saves and restores `yasc` and the pack stack only. Missing condition: the options that
`#pragma comment(option)` changed between the definition of the function and the end of the file must be those of the
definition while the body is replayed.

### Regression lock
none.

### Likely fix
Record the semantic option fields (`char_is_unsigned`, `opt_wrapv`, `no_strict_aliasing`, fp-contract, sanitize flags) in
`InlineFunc` where `fn->pack` is recorded (`save_function_body`), and set and restore them around the replay beside
`pp_pack_enter` / `pp_pack_leave`; or capture the option pragma as a replay token like `TOK_PACK_REPLAY`.
The same state is lost on two other paths (see `deferred-body-ignores-option-pragma.md`).

**Fix complexity:** M
