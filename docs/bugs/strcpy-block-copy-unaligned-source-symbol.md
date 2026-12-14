# strcpy from a const char array folds to BLOCK_COPY whose LDM reads an unaligned symbol

**Status:** open · **Severity:** correctness (miscompile, fault at run time) · **Found:** 2026-12-07 (review of `dfe_rewrite`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`strcpy(local, msg)` with `static const char msg[]` becomes `BLOCK_COPY` and is emitted as `LDMIA`/`STMIA`. A `char` array
in `.rodata` need not be word aligned; `LDM` faults on an unaligned base.

## Reproducer
```c
#include <stdio.h>
#include <string.h>
static const char pad[] = "x";
static const char msg[] = "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
__attribute__((noinline)) void a2(void) { char a[100]; strcpy(a, msg); printf("%s\n", a); }
int main(void) { printf("%s\n", pad); a2(); return 0; }
```
| | output |
|---|---|
| gcc, clang, tcc -O0 | `x`, then the 72 characters |
| tcc -O1, -O2, -Os | `x`, then exit 1 (fault in `a2`) |

Programs `out/al2.c`, `out/al.c` (judge `hit`).
`nm` puts `msg` at `.rodata+2`; `a2` does `ldr r1, =msg; ldmia.w r1!, {r2, r3, ip}`.
The result is the same with `TCC_DISABLE_PASS=frame_dfe` (exit 1 after `x`), so `dfe_rewrite` is not the cause.

## Root cause
Pass: the strcpy-to-BLOCK_COPY rewrite in `str_strcpy.c` (TCC_DISABLE_PASS=ssa_string_fold, string_calls or frame_dfe does not fix it; no knob found for this rewrite, so the guard below is named by reading and by the emitted LDM). `source/opt/ssa/string/str_strcpy.c: strcpy_prepare` (lines 61-65) tests only `sr->addend & 3`. Its comment says "String literals are
word-aligned", but the source symbol may be a named `const char` array with alignment 1.
By reading (not shown by a program): `arm-thumb-call.c: tcc_gen_machine_block_copy_mop` makes the same assumption (addend only), and so does the guard in
`source/ir/frame_dfe.c: dfe_rewrite` (line 1235). Related condition, different code: `load-mop-symbol-ldrd-ignores-access-alignment.md` (a `char` array symbol taken as 4-byte aligned for LDRD).

Missing condition: the address of the source symbol plus the addend is a multiple of 4, not only the addend.

## Regression lock
none

## Likely fix
In `strcpy_prepare`, decline unless the symbol's section offset (`elfsym(sym)->st_value + addend`) and section alignment
guarantee word alignment; decline for symbols not yet defined or external.

**Fix complexity:** S
