# x86_64 inline asm: a block-scope `static` as a symbol operand binds to the file-scope name (undefined symbol, or the wrong object)

**Status:** open · **Severity:** correctness (miscompile; rejects-valid without a global of that name) · **Found:** 2026-12-11 (Sonnet review of `subst_asm_operand`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`"m"(s)` / `"+m"(s)` where `s` is a block-scope `static` makes x86_64-tcc print the operand as `s(%rip)` and then
resolve the name `s` in the assembler at file scope. With no file-scope `s` the link fails with
`undefined symbol 's'`; with a global `int s` in the same unit the asm silently reads the global instead of the
static. File-scope statics and globals work (out/e2.c).

## Reproducer
`out/e4.c` (silent wrong code):
```c
// expect: 43
#include <stdio.h>
int s = 100;
__attribute__((noinline)) int h(int i){ static int s=42; int r; __asm__("movl %1, %0":"=r"(r):"m"(s)); return r+i;}
int main(void){ printf("%d\n",h(1)); return 0;}
```
`out/e1.c` (the same without the global `s`) and `out/e3.c` (`"+m"`), `out/d3.c`: link error.

| compiler | e4.c | e1.c |
|---|---|---|
| hosts (gcc, clang; stated output) | `43` | `43` |
| x86_64-tcc -O0, -O1, -O2 | `101` | `tcc: error: undefined symbol 's'` |

`nm` of the e1 object (`-c`) shows both `d s` (the static, a local symbol under its C name) and `U s` with an
`R_X86_64_PC32 s - 4` relocation from the asm instruction: the asm reference made a second, global symbol.

## Root cause
Pass: none (x86_64 inline-asm operand substitution + assembler name lookup).
`source/backend/arch/x86_64/x86_64-asm.c`: `subst_asm_operand`, lines 1599-1607, prints `get_tok_str(sv->sym->v)`
and enters the C symbol into the asm label table (`get_asm_sym(..., sv->sym)`) only for anonymous symbols
(`v >= SYM_FIRST_ANOM`). The text is then assembled by `tcc_assemble_inline` (`source/frontend/tccasm.c`,
`tcc_asm_emit_inline`), where `asm_label_find` (tccasm.c:132-143) resolves the name with `sym_find`. Inference (not
traced in a debugger): the inline asm is emitted during IR codegen, after the function's block scope has been popped,
so `sym_find("s")` sees only the file-scope `s` (e4) or nothing, and `asm_label_push` creates a new global undefined
`s` (e1). The ELF symbol of the static is not renamed (`nm` shows `s`); the name lookup is what goes wrong.

Missing condition: a symbol operand whose C symbol is not file-scope must be bound to that C symbol, not looked up
again by name at assembly time.

## Regression lock
None.

## Likely fix
In `subst_asm_operand`, do what the anonymous-symbol branch does for every symbol that has a block scope
(`sv->sym->sym_scope` / a local static): print a private label name and enter it with
`get_asm_sym(tok_alloc_const(label), sv->sym)` so the assembler finds the static's own symbol. Printing the plain C
name and calling `get_asm_sym` with it is not enough when a file-scope `s` exists (e4), since `asm_label_find` would
return the global.

**Fix complexity:** S
