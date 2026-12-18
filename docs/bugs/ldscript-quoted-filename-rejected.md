# Linker script `INPUT`/`GROUP` rejects double-quoted filenames (`filename expected`)

**Status:** open · **Severity:** correctness (valid link rejected) · **Found:** 2026-12-16 (review of `ld_next`) · **Reported by:** Antigravity, 2026-12-16

## Summary
The linker-script lexer `ld_next` (`source/obj/tccelf_ld.c:327`) does not recognize double-quoted strings (`"..."`). Valid GNU ld scripts using quoted paths in `INPUT` or `GROUP` (such as `INPUT ( "/lib64/libm.so.6" )`) fail to link with `error: filename expected`, while GNU `ld.bfd` accepts them.

## Reproducer
`out/ld4.c` (x86_64 mode):
```c
#include <stdio.h>
#ifdef __TINYC__
#pragma comment(option, "out/s4.ld")
#endif
__attribute__((noinline)) int add4(int x) { return x + 4; }
int main(void) {
    printf("%d\n", add4(38));
    return 0;
}
```
`out/s4.ld`:
```
INPUT ( "/lib64/libm.so.6" )
```

| build | result |
|---|---|
| hosts (clang, gcc) and `gcc out/ld4.c out/s4.ld` (GNU ld.bfd) | `42` (rc 0) |
| x86_64-tcc -O0 (judge: `error`), every level | `s4.ld: error: filename expected` / `s4.ld: unrecognized file type` |

Same error for `out/ld3.c` (`INPUT ( "0empty.ld" )`).

## Root cause
Pass: none (link step, every `-O` level).
`source/obj/tccelf_ld.c:334-451` (`ld_next`): the `switch (ch)` statement has no `case '"':` arm, so `"` hits `default:` (`448-450`) and returns `'"'` instead of `LD_TOK_NAME`; `ld_add_file_list` (`source/obj/tccelf_ld.c:505`) then fails with `filename expected`.

Missing condition: `ld_next` must lex `"..."` quoted strings (stopping at the closing `"` or `CH_EOF`) as `LD_TOK_NAME`.

## Regression lock
none

## Likely fix
Add a `case '"':` arm to `ld_next` in `source/obj/tccelf_ld.c` that reads characters into `name` (up to `name_size - 1`) until `"` or `CH_EOF` and returns `LD_TOK_NAME`.

**Fix complexity:** S
