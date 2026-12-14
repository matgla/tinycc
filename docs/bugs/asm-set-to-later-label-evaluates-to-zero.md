# `.set a, b` (or `a = b`) with `b` defined later silently makes `a` the absolute value 0

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-13 (Sonnet review of `asm_parse_directive`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
An alias to a symbol that is not yet defined is bound to absolute 0 instead of following the symbol.

## Reproducer
`out/b.c`:

```c
// expect: 42
#include <stdio.h>
__asm__(".syntax unified\n"
        ".thumb\n"
        ".data\n"
        ".set alias_b, later_b\n"
        ".global ptr_b\n"
        "ptr_b:\n"
        ".long alias_b\n"
        "later_b:\n"
        ".long 42\n"
        ".text\n");
extern int *ptr_b;
int main(void)
{
  printf("%d\n", ptr_b ? *ptr_b : -1);
  return 0;
}
```

Expected (GNU as: `alias_b` = `later_b` = 4) `42`; tcc prints `-1` (the pointer is NULL). Judge: `o0`. Verified on QEMU: the same wrong output at -O0, -O1, -O2 and -Os.

Pass: none (integrated assembler), so the result does not depend on the -O level.

## Root cause
`source/frontend/tccasm.c: set_symbol` (reached from the `.set` case of `asm_parse_directive` and from `name = expr`). A symbol first met in `asm_expr_unary` has no ELF symbol, so `elfsym(e.sym)` is NULL and `asm_new_label1(..., SHN_ABS, n)` is used with `n = 0`. A symbol that already has an ELF entry but is still undefined (`.long b` / `a = b` / `.long a` / `b: .long 3`) makes `a` an undefined symbol with value 0: objdump of the tcc object shows `*UND* a`, GNU as gives `a` the address of `b`.

Missing condition: an expression whose symbol is not yet defined must not be folded to a constant.

## Regression lock
none

## Likely fix
Keep the assignment pending (symbol + addend) and resolve it at the end of the assembly unit, or refuse it.

**Fix complexity:** M
