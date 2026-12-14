# -dump-ir and -dump-ir-passes sections do not name the function, and irexec cannot dump a function with IJUMP

**Status:** open · **Severity:** tooling (blocks bug finding) · **Priority:** top · **Found:** 2026-12-06 (stage-3 report review of the local review pipeline) · **Reported by:** qwen3.8-flash-next (gap), checked and rewritten by claude-opus-5-5

## Summary
The only dump that names its function is irexec's (`TCC_IR_EXEC_DUMP=1`: `=== irexec: f as the frontend wrote it ===`),
and irexec refuses functions it cannot run (docs/ir_checks.md "Not covered"; a computed goto gives
`unsupported: instruction IJUMP`). For such a function the other dumps are the only source, and their sections are
`=== IR BEFORE OPTIMIZATIONS ===` / `=== AFTER <pass> ===` with no function name: in a file with several functions the
review tools cannot tell which section is which, and the stage-3 report on a computed-goto miscompile had no IR at all
(it could not name a root cause).

## Reproducer
```c
#include <stdio.h>
static int g = 0x1234;
__attribute__((noinline)) int f(int x)
{
    int a = 0;
    void *targets[2] = { &&first, &&skip };
    if (x)
        goto *targets[1];
first:
    a = g + 1;
skip:
    int b = g & 0xff;
    return a + b;
}
int main(void) { printf("%d %d\n", f(0), f(1)); return 0; }
```
- `TCC_IR_EXEC=20 TCC_IR_EXEC_VERBOSE=1 TCC_IR_EXEC_DUMP=1 armv8m-tcc -O1 -c t.c`: `irexec: f: 0 of 20 inputs usable; unsupported: instruction IJUMP`, and only `main` is dumped.
- `armv8m-tcc -O1 -dump-ir -c t.c`: `=== IR BEFORE OPTIMIZATIONS ===` twice (f, then main), unnamed.
- `armv8m-tcc -O1 -dump-ir-passes=dce -c t.c`: `=== AFTER dce ===`, unnamed.
Wanted: `=== IR BEFORE OPTIMIZATIONS: f ===`, `=== AFTER dce: f ===` (and the END lines to match).

(This program is itself miscompiled at -O1/-O2/-Os, `4713 4713` instead of `4713 52`, even with every
TCC_DISABLE_PASS name disabled; that is a separate, not yet reported bug.)

## Root cause
source/opt/function_pipeline.c:423-425 (`IR BEFORE OPTIMIZATIONS`, and the other fixed sections) and
source/ir/dump.c:283 (`=== AFTER %s ===` in `tcc_ir_dump_after_pass`) print no function name, though the current symbol
is known there (irexec prints it with `get_tok_str(sym->v, NULL)`).

## Regression lock
None.

## Likely fix
Option 1 (S): add the function name to every section header and END line of `-dump-ir` and `-dump-ir-passes`
(`=== AFTER %s: %s ===`); update the tools that match the old headers (grep `IR BEFORE OPTIMIZATIONS` and `=== AFTER`
in scripts/ and tests/).
Option 2 (M): let `TCC_IR_EXEC_DUMP` print the frontend IR of a function irexec does not run, marked unsupported.
Not verified.

**Fix complexity:** S
