# Linker script: `?` wildcard in section pattern (`*(.mysec?)`) is split and matched as an exact name

**Status:** open · **Severity:** correctness (wrong link layout / miscompile) · **Found:** 2026-12-16 (review of `ld_parse_section_pattern`) · **Reported by:** Antigravity, 2026-12-16

## Summary
The linker-script lexer (`ld_is_name_char`, `source/obj/tccld.c:144-147`) omits `'?'`, and `ld_parse_section_pattern` (`source/obj/tccld.c:949`) checks only `strchr(pat->pattern, '*') != NULL` to mark `LD_PAT_GLOB`. A pattern like `*(.mysec?)` is therefore split into an `LD_PAT_EXACT` pattern `".mysec"` and a skipped `'?'` token, matching `.mysec` instead of `.mysec1` even though line 951 computes `strcspn(pat->pattern, "*?")` and `ld_section_matches_pattern` (`tccld.c:1719`) implements `'?'`.

## Reproducer
`out/pat_qmark.c` with `out/pat_qmark.ld` (the mps2-an505 script with `*(.mysec?)` inside `.bss (NOLOAD)`):
```c
#include <stdio.h>
#ifdef __TINYC__
#pragma comment(option, "-Tout/pat_qmark.ld")
#endif
__attribute__((section(".mysec1"), used)) int a = 0;
__attribute__((section(".mysec"), used)) int b = 7;
__attribute__((noinline)) int get(int x) { return x; }
int main(void) {
    printf("%d %d\n", get(a), get(b));
    return 0;
}
```
| build | output |
|---|---|
| hosts (gcc, clang) | `0 7` |
| armv8m-tcc -O0 (`DIR/judge`: `o0`) | `0 0` |

Control `out/pat_qmark_ctrl.c` / `out/pat_qmark_ctrl.ld` (without `*(.mysec?)`): `DIR/judge` verdict `same` (`0 7`). Linking `pat_qmark.ld` directly with `arm-none-eabi-ld` places `.mysec1` in `.bss` (`NOBITS`) and keeps `.mysec` as `PROGBITS`; `armv8m-tcc` places `.mysec` in `.bss` (`NOBITS`) and leaves `.mysec1` as `PROGBITS`.

## Root cause
Pass: none (linker script parser, every level).
- `source/obj/tccld.c:144-147` (`ld_is_name_char`): accepts `isalnum(c) || c == '_' || c == '.' || c == '*' || c == '$' || c == '-'`, omitting `'?'`.
- `source/obj/tccld.c:232-270` (`ld_next_token`): a leading `'?'` is also not recognized as starting a section-pattern name.
- `source/obj/tccld.c:949` (`ld_parse_section_pattern`): `pat->type = (strchr(pat->pattern, '*') != NULL) ? LD_PAT_GLOB : LD_PAT_EXACT;` omits `'?'` (unlike line 951 `strcspn(pat->pattern, "*?")`).

Missing condition: `'?'` must stay part of linker-script name/pattern tokens and be classified as `LD_PAT_GLOB` alongside `'*'`.

## Regression lock
none

## Likely fix
Include `'?'` in `ld_is_name_char` (and as a pattern token start inside section patterns, or `starts_name` when appropriate without breaking expression tokens) and check `strpbrk(pat->pattern, "*?") != NULL` at `source/obj/tccld.c:949`.

**Fix complexity:** S
