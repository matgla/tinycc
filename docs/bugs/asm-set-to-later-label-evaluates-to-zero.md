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

`tests/ir_tests/1011_asm_set_target_outside_unit.c` — the reviewer's finding:
the target is defined *outside* the asm unit (a C global declared before the
block and defined after it, the `name = expr` spelling with a C global defined
after the block, a label in a later asm unit). `bench/basecheck.py` shows it
failing on the unfixed compiler at -O0, -O1, -O2 and -Os (the alias folds to
0, `-1` printed) and passing on the fixed one at all four.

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
  `asm_resolve_pending_sets()` gives each pending alias the target's section and
  value once the target has one. It repeats until nothing more resolves, so an
  alias of an alias follows the chain (`alias_f -> mid_f -> later_f`); a newer
  assignment of the same name cancels an older pending one, and a real
  definition of the name (`VT_EXTERN` cleared) wins.
- The first fix resolved the pending assignments at the end of each assembly
  unit and folded every still-unresolved alias to `SHN_ABS` with the addend.
  The reviewer (Flash-Next 3.8) found that this repeats the report's symptom
  and regresses what the old code did right: a target whose ELF entry is
  undefined because it is resolved at link time — a C global in another object,
  a linker-script symbol such as `_estack` — must not be concluded at the unit
  end: the old `esym ? esym->st_shndx : SHN_ABS` left the alias `SHN_UNDEF`,
  so the link provided the symbol or failed loudly, while the first fix made
  the alias the absolute value 0 and the link silently succeeded with a wrong
  value. The same missing condition — a symbol that is not defined yet must not
  be concluded — sat in a second place: the end of an asm unit is not the end
  of the file, so a target defined outside the unit (a C global after the
  `__asm__` block, a label in a later asm unit) was treated as unresolvable and
  folded to 0 as well.
- Fix: the pending assignments are kept until the end of the file. The
  end-of-unit resolution stays (chains inside a unit still resolve there), and
  `tcc_asm_end_file()` — called from `tcc_compile` before `tccelf_end_file`
  reads the symbols — resolves the rest. Only at the file end may an unresolved
  alias get its last value, and a target with an ELF entry is never folded:
  - target with an ELF entry but no value (`SHN_UNDEF` at the file end): the
    alias stays `SHN_UNDEF` with the addend, exactly what the code before the
    pending assignments gave it — the link resolves it or fails loudly;
  - target the file never saw (no ELF entry): `SHN_ABS` with the addend, the
    value the expression folded to, so nothing that linked before fails to
    link;
  - target defined later in the file (C definition after the block, label in a
    later asm unit): the alias gets the target's final section and value, as
    GAS does — this is the finding's case, and it now works instead of
    becoming 0.
- Test: `tests/ir_tests/1010_asm_set_to_later_label.c` (the first fix's test:
  fails on the unfixed compiler at all four levels, passes on the fixed one)
  and `tests/ir_tests/1011_asm_set_target_outside_unit.c` (the finding's case:
  `bench/basecheck.py` — base FAIL at -O0, -O1, -O2, -Os with `-1` printed,
  this tree PASS at all four). The link-resolvable shape, whose target already
  has an undefined ELF entry when the `.set` is read, is checked on the
  objects: with the target defined later in the file the alias now gets the
  target's section and value and the program links and reads it (the unfixed
  compiler fails the link with `undefined symbol`, the first fix printed 0),
  and with the target never defined in the file the alias stays `UND` exactly
  as on the unfixed compiler (the first fix made it `ABS 0` and the link
  stopped failing).
- Code size: `bench/finish.py` — unchanged at every level: -O1 7293692 →
  7293692 (+0), -O2 6218454 → 6218454 (+0), -Os 6057684 → 6057684 (+0);
  "no function grew" (the 6 "new" functions are the `main`s of tests 1010 and
  1011, which the base CSV predates). The IR suite (19836 passed, 201 skipped,
  2 xfailed), the golden IR snapshots and the same suite on the ASan + LSan
  build (19761 passed, 265 skipped, 2 xfailed) are clean.
- Not covered: an immediate that reads such an alias (`mov r0, #a` with
  `.set a, b` where `b` comes later) — the alias has no value where the
  instruction is encoded, so the operand is dropped or refused instead of
  silently 0: that is `docs/bugs/asm-symbolic-immediate-dropped-operand.md`.
  Re-assigning a `.set` symbol that already has a value keeps the references
  written before it at the old value (`asm_new_label1` adds a second ELF symbol
  of the name): reported as
  `docs/bugs/asm-set-reassign-keeps-earlier-references-at-old-value.md`.
