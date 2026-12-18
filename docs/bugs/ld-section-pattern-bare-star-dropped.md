# Linker script: standalone `*` section pattern (`*(*)` / `KEEP(*(*))`) is silently dropped

**Status:** open · **Severity:** correctness (wrong link layout / miscompile) · **Found:** 2026-12-16 (review of `ld_parse_section_pattern`) · **Reported by:** Antigravity, 2026-12-16

## Summary
When `*` appears as a standalone section pattern inside `*(...)` (such as `*(*)` or `KEEP(*(*))`), `ld_next_token` emits token `'*'` rather than `LDTOK_NAME`. `ld_parse_section_pattern` (`source/obj/tccld.c:944`) only accepts `LDTOK_NAME` or `'.'`, so `'*'` falls into the `else` branch at line 955 and is skipped, leaving the output section with no pattern (and dropping `KEEP` protection under `--gc-sections`).

## Reproducer
`out/pat_star.c` with `out/pat_star.ld` (the mps2-an505 script with `KEEP(*(*))` in `.init_array`):
```c
// flags: -Wl,--gc-sections
#include <stdio.h>
#ifdef __TINYC__
#pragma comment(option, "-Tout/pat_star.ld")
#endif
static int flag = 0;
__attribute__((constructor)) static void init_fn(void) { flag = 42; }
__attribute__((noinline)) int get_flag(void) { return flag; }
int main(void) {
    printf("%d\n", get_flag());
    return 0;
}
```
| build | output |
|---|---|
| hosts (gcc, clang) | `42` |
| armv8m-tcc -O0 (`DIR/judge`: `o0`) | `0` |

Control `out/pat_star_ctrl.c` / `out/pat_star_ctrl.ld` (with `KEEP(*(.init_array*))` in the same position): `DIR/judge` verdict `same` (`42`). Verified also via CLI against `arm-none-eabi-ld` with `*(*)` at the end of `.bss`: GNU ld matches `.mysec` into `.bss`, whereas `armv8m-tcc` leaves `.bss` at size 0 and `.mysec` as an orphan.

## Root cause
Pass: none (linker script parser, every level).
- `source/obj/tccld.c:232-248` (`ld_next_token`): a standalone `'*'` followed by `')'` or whitespace returns `p->tok = '*'` with `p->tok_buf = "*"`.
- `source/obj/tccld.c:944` (`ld_parse_section_pattern`): checks `else if (p->tok == LDTOK_NAME || p->tok == '.')`, omitting `p->tok == '*'`.

Missing condition: a standalone `'*'` token inside a section pattern list must be accepted as a wildcard pattern (`LD_PAT_GLOB`) rather than skipped.

## Regression lock
none

## Likely fix
Accept `p->tok == '*'` at `source/obj/tccld.c:944` (`else if (p->tok == LDTOK_NAME || p->tok == '.' || p->tok == '*')`).

**Fix complexity:** S
