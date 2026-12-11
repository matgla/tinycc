# `_Pragma` in a macro's replacement list acts after the rest of the list is already expanded (`pop_macro` too late)

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `next`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A `_Pragma` that a macro expands to is carried out only when `next()` reads it from the finished expansion, but the
tokens after it in the same replacement list were already macro-expanded in one go by `macro_subst_tok`. So a
`_Pragma("pop_macro(\"X\")") X` in a replacement list expands `X` with the definition from before the pop. gcc and
clang carry out the pragma first, then rescan `X` under the restored definition. Every -O level (preprocessor).

## Reproducer
`out/pr2.c`:
```c
#include <stdio.h>
#define X 1
#pragma push_macro("X")
#undef X
#define X 2
#define M _Pragma("pop_macro(\"X\")") X
__attribute__((noinline)) static int f(void) { return M; }
int main(void) { printf("%d\n", f()); return 0; }
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `1` |
| tcc -O0, -O1, -O2, -Os | `2` |

Judged `o0`; the -O levels were run on QEMU with `tcc_run`. Control: the same `_Pragma(...) X` written directly in
`f` (not through `M`) prints `1` at -O0 and -O1, so `pop_macro` itself works; only the order inside a macro is wrong.

## Root cause
Pass: none (preprocessor, before any IR).
source/frontend/tccpp.c, `next`: line 8414 `macro_subst_tok(&tokstr_buf, &nested_list, s)` expands the whole
replacement list of `M`, `X` included (giving `2`), into `tokstr_buf`; only afterwards, when `next` returns the
`_Pragma` token from that buffer, line 8458 calls `handle_pragma_operator` (8218), which runs the pop. By then `X`
is already `2`. (From reading the code and the control run; not traced in a debugger.)
Missing condition: a `_Pragma` met while substituting a replacement list must be carried out before the tokens that
follow it are rescanned.

## Regression lock
none

## Likely fix
In `macro_subst` (the rescan of a replacement list), stop at `TOK__Pragma`: process it there (as `handle_pragma_operator`
does), or end the substituted chunk at the `_Pragma` and leave the following tokens unexpanded so `next` rescans them
after the pragma. Watch the `-E` path, which re-emits the pragma as `#pragma` text.

**Fix complexity:** M
