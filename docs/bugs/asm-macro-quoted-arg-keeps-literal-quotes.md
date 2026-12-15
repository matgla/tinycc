# `.macro` quoted argument keeps literal `"` quotes when substituted into a string (`asm_macro_arg_text`)

**Status:** open · **Severity:** wrong code (`.data` string mismatch at every `-O` level) · **Found:** 2026-12-15 (local review of `tccasm__pending_sets_cancel_15`) · **Reported by:** Antigravity

## Summary

When a GAS `.macro` is invoked with a quoted string argument (e.g. `qm "hello"`) and substituted via `\a` inside `.asciz "pre_\a"`, `asm_macro_arg_text` emits the literal surrounding quote characters (`pre_"hello"`) instead of unquoting the string argument (`pre_hello`), differing from GCC, Clang, and GNU `as`.

## Reproducer

Tested with `review_pipeline.py eval` (verdict `o0`) and `armv8m-tcc -c` + `arm-none-eabi-objdump -s -j .data`:

```c
#include <stdio.h>

__asm__(
    ".data\n"
    ".macro qm a\n"
    ".asciz \"pre_\\a\"\n"
    ".endm\n"
    ".global q_str\n"
    "q_str:\n"
    "qm \"hello\"\n"
    ".text\n"
);

extern char q_str[];

int main(void)
{
    printf("%s\n", q_str);
    return 0;
}
```

- Host `gcc -O2`, `clang -O2`, `arm-none-eabi-as`: prints `pre_hello`.
- `armv8m-tcc -O0` (and `-O1`/`-O2`/`-Os`): prints `pre_"hello"` (`.data` bytes `70 72 65 5f 22 68 65 6c 6c 6f 22 00`).

## Root cause

`source/frontend/tccasm.c:262-286` (`asm_macro_arg_text`):

`tcc_assemble_internal` (`tccasm.c:2351`) parses `.macro` call arguments with `PARSE_FLAG_TOK_STR`, producing `TOK_STR` for `"hello"`. `asm_macro_arg_text` falls into `get_tok_str(TOK_STR, &cv)` at line 281, which wraps the string contents in `"` characters instead of stripping the GAS-style macro-argument quotes (`tokc.str.data` directly).

## Regression lock

none.

## Likely fix

In `asm_macro_arg_text`, handle `tok == TOK_STR` (when used as a macro argument) by appending the unquoted `tokc.str.data` bytes (or matching GAS quoting rules in `tcc_assemble_internal` / `asm_macro_arg_text`).

**Fix complexity:** S
