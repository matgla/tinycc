# `#pragma comment(option, "-g")` crashes tcc at the end of every file (tcc_debug_end)

**Status:** open · **Severity:** correctness (rejects valid code: compiler segfault) · **Found:** 2026-12-08 (Sonnet review of `gc_sections`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
Turning debug info on with `#pragma comment(option, "-g")` inside the source makes armv8m-tcc segfault when the
translation unit ends, even for a file that holds nothing else. The same file with `-g` on the command line compiles.
Same family as `pragma-option-b-crashes-on-static-data.md` (an option whose state is set up only at startup), but a
different option and different code.

## Reproducer
```c
#pragma comment(option, "-g")
```
`armv8m-tcc -ccompat -w -O0 -mcpu=cortex-m33 -mthumb -mfloat-abi=soft -c x.c -o x.o`

| build | result |
|---|---|
| gcc / clang (`#pragma comment` ignored or under `#ifdef __TINYC__`) | compiles |
| tcc -O0, -O1, -O2, -Os with the pragma | Segmentation fault (exit 139) |
| tcc -O0 with the pragma and `-g` on the command line | compiles |
| tcc -O0, `-g` on the command line, no pragma | compiles |

Found by `out/dbg.c` of this pack and `tccelf_load__tcc_load_object_file/out/dbg.c` (judge: `error`, segfault in the
make step). gdb: `#0 tcc_debug_end` <- `tccgen_compile` <- `tcc_compile`.

## Root cause
Pass: none (driver / debug info).
`source/obj/tccelf.c:64-68` calls `tcc_debug_new` (which allocates `s1->dState`, `source/obj/tccdbg.c:708-709`) only
when `do_debug` is set when the ELF sections are made. `source/frontend/tccpp.c:5046` applies the pragma with
`tcc_set_options`, which sets `do_debug` later. `tcc_debug_start` (`tccdbg.c:1495`) and `tcc_debug_end`
(`tccdbg.c:1707`) then see `do_debug` set; `debug_next_type` is `s1->dState->debug_next_type` (`tccdbg.c:682`), so
line 1707 reads through a NULL `dState`. The NULL `dState` is an inference from the code; gdb shows only the fault
in `tcc_debug_end`.
Missing condition: debug info may only be in effect when its state and sections exist.

## Regression lock
none

## Likely fix
Refuse `-g` in `#pragma comment(option)` with a diagnostic, or create the debug state and sections lazily when the
pragma turns `do_debug` on (before `tcc_debug_start` ran, debug info for the file start is missing anyway).

**Fix complexity:** S
