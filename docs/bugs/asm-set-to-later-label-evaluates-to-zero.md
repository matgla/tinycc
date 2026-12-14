# `.set a, b` (or `a = b`) with `b` defined later silently makes `a` the absolute value 0

**Status:** ready to verify · **Severity:** correctness (miscompile) · **Found:** 2026-12-13 (Sonnet review of `asm_parse_directive`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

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

`tests/ir_tests/1010_asm_set_to_later_label.c` — the reproducer plus the
neighbouring patterns (the `name = expr` spelling, an addend, an alias chain, an
alias referenced before the `.set`, and the cases that were already correct).
`bench/basecheck.py` shows it failing on the unfixed compiler at -O0, -O1, -O2
and -Os and passing on the fixed one.

## Likely fix
Keep the assignment pending (symbol + addend) and resolve it at the end of the assembly unit, or refuse it.

**Fix complexity:** M

## Fix (ready to verify)

- Problem: `source/frontend/tccasm.c: set_symbol` evaluated the expression where
  the `.set` (or `name = expr`) is written. A symbol not yet in the symbol table
  gave `elfsym(e.sym) == NULL`, so `asm_new_label1(..., SHN_ABS, n)` made the
  alias the absolute value 0; a symbol already present but still undefined gave
  it the target's `SHN_UNDEF` and 0. No check asked whether the symbol has a
  value.
- Change: `set_symbol` keeps such an assignment pending instead — the alias
  token, the target token and the expression's constant part — and defines the
  alias as an undefined symbol, so `.global` and references to it keep working.
  `asm_resolve_pending_sets()`, called at the end of every assembly unit
  (`tcc_assemble`, `tcc_assemble_inline`) and so before `tccelf_end_file` reads
  the symbols, gives each pending alias the target's section and value. It
  repeats until nothing more resolves, so an alias of an alias follows the chain
  (`alias_f -> mid_f -> later_f`); a newer assignment of the same name cancels
  an older pending one, and a real definition of the name (`VT_EXTERN` cleared)
  wins. A target the unit never defines keeps the value the assignment had
  before, so nothing that linked before fails to link. Checked against
  `arm-none-eabi-as`, which gives `alias_b`, `mid_f` and `alias_f` the target's
  address.
- Test: `tests/ir_tests/1010_asm_set_to_later_label.c` (fails on the unfixed
  compiler at -O0, -O1, -O2 and -Os; passes on the fixed one at all four).
  Cases 1-5 are the bug: the report's reproducer unchanged, the `name = expr`
  spelling, `later + 4`, an alias chain, an alias referenced before its `.set`.
  Cases 6-8 are what the fix must not break: a target defined *before* the
  `.set`, a constant `.set` read as an instruction immediate, and an alias of a
  label in another section.
- Code size: `bench/finish.py` — unchanged at every level: -O1 7293692 →
  7293692 (+0), -O2 6218454 → 6218454 (+0), -Os 6057684 → 6057684 (+0);
  "no function grew". The IR suite (19834 passed, 201 skipped, 2 xfailed), the
  golden IR snapshots and the same suite on the ASan + LSan build are unchanged.
- Not covered: an immediate that reads such an alias (`mov r0, #a` with
  `.set a, b` where `b` comes later) — the alias has no value where the
  instruction is encoded, so the operand is dropped or refused instead of
  silently 0: that is `docs/bugs/asm-symbolic-immediate-dropped-operand.md`.
  Re-assigning a `.set` symbol that already has a value keeps the references
  written before it at the old value (`asm_new_label1` adds a second ELF symbol
  of the name): reported as
  `docs/bugs/asm-set-reassign-keeps-earlier-references-at-old-value.md`. A
  target the unit never defines, and a target that is a C symbol defined after
  the asm statement, keep the value they had before.
