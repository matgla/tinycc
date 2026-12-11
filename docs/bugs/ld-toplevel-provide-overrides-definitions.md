# Top-level `PROVIDE(sym = v);` in a linker script is parsed as a plain assignment and overrides an object's definition

**Status:** open · **Severity:** correctness (wrong link result) · **Found:** 2026-12-11 (Sonnet review of `ld_script_parse`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`PROVIDE` / `PROVIDE_HIDDEN` outside `SECTIONS { }` are not recognised by `ld_script_parse`. The command name falls
in the "unknown command" branch, which only acts when the next token is `=`; the `(` is then skipped by the loop's
`else` (non-name token), and the `sym = expr` inside the parentheses is taken for a top-level symbol assignment:
`defined = 1`, visibility stays `LD_SYM_GLOBAL`. In GNU ld PROVIDE defines the symbol only if no input object defines
it, so the object's `vv` must win.

## Reproducer
`out/t2.c` with `out/t2.ld` (the mps2-an505 linker_script.ld with the line `PROVIDE(vv = 5);` in front):
```c
#include <stdio.h>
#ifdef __TINYC__
#pragma comment(option, "-T.../out/t2.ld")
#endif
int vv = 3;
__attribute__((noinline)) int get(void){ return vv; }
int main(void){ printf("%d\n", get()); return 0; }
```
| build | output |
|---|---|
| hosts (clang, gcc; no script) | `3` |
| tcc -O0 (judge: `o0`) | `353370113` (vv's address is 5: the word at address 5 is read) |
| tcc -O1 | `353370113` |

Control `out/t8.c` / `out/t8.ld` (the same `PROVIDE(vv = 5);` as the first line inside `SECTIONS {`): tcc -O0 prints
`3`, so only the top-level form is wrong. (`out/t6.ld` is the script without any PROVIDE: prints 3.)

## Root cause
Pass: none (link step, every level). source/obj/tccld.c, `ld_script_parse`: the top-level loop handles MEMORY, PHDRS,
SECTIONS, ENTRY and the skipped commands (1483-1501); every other name goes to the `else` at 1504-1527, which
treats `name = expr` as an unconditional definition. A name followed by `(` does nothing there, and the next loop
iterations skip `(` and then parse `vv = 5` as a plain assignment. PROVIDE/PROVIDE_HIDDEN are handled only inside
the SECTIONS contents parser (line 1014); `HIDDEN` is handled nowhere (inferred from reading; not run).
Missing condition: a top-level name followed by `(` must not have the assignment inside its parentheses treated as an
unconditional definition; PROVIDE/PROVIDE_HIDDEN must get their conditional semantics.

## Regression lock
none

## Likely fix
Handle PROVIDE and PROVIDE_HIDDEN in `ld_script_parse` as the SECTIONS contents parser does at line 1014 (set the
LD_SYM_PROVIDE / LD_SYM_PROVIDE_HIDDEN visibility, consume the closing `)` and `;`), or share that code; skip an
unknown `NAME ( ... )` command as a whole instead of falling into its contents.

**Fix complexity:** S
