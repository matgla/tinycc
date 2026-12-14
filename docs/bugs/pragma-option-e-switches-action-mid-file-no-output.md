# `#pragma comment(option, "-E")` switches tcc to preprocess-only mid-file: exit 0 and no output file at all

**Status:** open · **Severity:** correctness (rejects valid code: no object written, exit status 0) · **Found:** 2026-12-10 (rework of the Sonnet review of `pp_system_header_pp`) · **Reported by:** Sonnet 5.5 (Claude Code) (review), claude-opus-5-5 (program and verification)

## Summary
`#pragma comment(option, "-E")` runs `tcc_set_options` while the file is being compiled and sets
`s1->output_type = TCC_OUTPUT_PREPROCESS` (only a warning, "-E: overriding compiler action already specified",
hidden by `-w`). The compile already chose `tccgen_compile`, so nothing is preprocessed to an output either; but every
step after the parse looks at the new output type and skips its work: no `tccelf_end_file`, no object, no executable,
and tcc exits 0. Later pragmas the -E path keeps as tokens for an output that is never written (`#pragma comment` after
a `_Pragma`, `#pragma tcc c_begin`) reach the parser and fail the compile. Same family as
`pragma-option-g-crashes-in-tcc-debug-end.md` and `pragma-option-b-crashes-on-static-data.md` (an option that only
works from the command line), a different option and different code.

## Reproducer
`out/e1.c` (judge: `o0`, tcc -O0 run gives exit 1 with no output because no executable was built):
```c
#include <stdio.h>
#ifdef __TINYC__
#pragma comment(option, "-E")
#pragma GCC system_header
#endif
__attribute__((noinline)) int f(int a){ return a*3+1; }
int main(void){ printf("%d\n", f(4)); return 0; }
```
Smallest form: `#pragma comment(option, "-E")` followed by `int main(void){ return 0; }`.

| build | result |
|---|---|
| gcc / clang (pragma under `#ifdef __TINYC__`) | prints `13` |
| `armv8m-tcc -c e1.c -o e1.o`, -O0 / -O1 | exit 0, warning only without -w, **no e1.o written**, nothing on stdout |
| `armv8m-tcc -nostdlib x.c -o x.elf` (smallest form) | exit 0, **no x.elf** |
| judge, e1.c | `o0`: host (0, '13\n'), tcc -O0 (1, '') |
| judge, `out/e4.c` (adds `_Pragma("tcc c_begin")` and `#pragma comment(option, "-c")`) | `error`: `e4.c:6: error: identifier expected` |

## Root cause
Pass: none (driver).
`source/frontend/tccpp.c:5046` applies the pragma with `tcc_set_options`; `source/driver/libtcc.c:5218-5219`
(`TCC_OPTION_E`) -> `set_output_type` (libtcc.c:4794-4797) overwrites `s->output_type` mid-file. `tcc_compile` decided
compile-vs-preprocess before the parse (`source/driver/libtcc.c:2545`), but afterwards tests the type again:
`libtcc.c:2574` skips `tccelf_end_file`, and `source/driver/tcc.c:707-710` skips writing the output file for
`TCC_OUTPUT_PREPROCESS` (and `s1->ppfp` was never opened, `tcc.c:545`). In the pragma machinery the -E branches now run
on a compile (`tccpp.c:4934` `pp_system_header_pp`, `tccpp.c:8253` `pp_yasc_mark`: line counts of the coverage build),
and pragmas that -E keeps for its output are handed to the parser as tokens (e4.c's error; inference from
the -E pass-through in `pragma_parse`, not traced further).
Missing condition: an option that changes the compiler action (-E, -c, -S, -o, ...) must not be accepted from
`#pragma comment(option)` once compilation has started.

## Regression lock
none

## Likely fix
In the pragma path, refuse (error) the action options (`-E`, `-c`, `-S`, `-r`, `-o`, `-run`, `-shared`, ...), e.g. a
flag in `tcc_set_options` set by `pragma_parse`, checked in `set_output_type`.

**Fix complexity:** S
