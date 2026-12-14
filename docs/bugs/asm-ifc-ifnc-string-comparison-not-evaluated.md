# `.ifc` and `.ifnc` are refused: their string comparison is not evaluated, only their nesting is counted

**Status:** open · **Severity:** rejects valid code (integrated assembler) · **Found:** 2026-12-14 (while fixing `docs/bugs/asm-elseif-and-other-if-forms-misassembled-in-skipped-block.md`) · **Reported by:** Qwen3.8-Flash-Next IQ3_XXS

## Summary

The conditional-assembly family is now recognised in full, but the two
string-comparison forms of it are still not evaluated: `.ifc "str",text` and
`.ifnc "str",text` reach `asm_cond_condition`, whose default case says
`unsupported assembler directive .ifc`.  A block that is skipped counts them, so
its `.endif` closes the right block; a live one stops the compile where GNU as
decides the condition and assembles a branch.

## Reproducer

```c
__asm__(".data\n.global g\n.balign 4\ng:\n.ifc \"foo\",foo\n.long 1\n.else\n.long 2\n.endif\n.text\n");
```

`./armv8m-tcc -c` (any -O level, the assembler is not an optimisation pass):

```
error: unsupported assembler directive .ifc
```

GNU as — x86 (`gcc -c`) and ARM (`arm-none-eabi-gcc -c`) alike — accepts it and
takes the `.else` branch; the `.ifnc` spelling takes its own branch.

## Root cause

`source/frontend/tccasm.c: asm_cond_condition` — the `.ifXX` token range is
complete (`.if`, `.ifdef`, `.ifndef`, `.ifeq`, `.ifne`, `.ifc`, `.ifnc`), but
the case that compares operand text with a quoted string is missing, so the
family's `default:` refuses it.

What a fix must reproduce was not pinned down here.  With the binutils on this
machine (x86 and arm-none-eabi alike) `.ifc` was false and `.ifnc` true for
every spelling tried — `"foo",foo`, `"foo", foo`, `"foo",\arg` for a macro
argument equal to `foo`, `",foo",,foo` — while `.ifc ","` was true and a bare
`.ifc "foo"` (no comma) GAS refuses with "bad format for ifc or ifnc".  That is
not the documented rule ("if the rest of the line matches string"), so the rule
has to be established against binutils before writing the case.

`.elsec` is the other odd member of the family and needs no report: GAS accepts
only the bare `.elsec` (any operand is "junk at end of line") and treats it as
the unconditional `.else`, which is what the assembler now does.

## Regression lock

none. `tests/ir_tests/1008_asm_elseif_and_if_forms_in_skipped_block.c` uses
`.ifc` only inside a block that is skipped, where the counting is already right.

## Likely fix

Read the operand the way GAS does — a quoted string, then the text to compare
with it — and test that comparison, once the rule above is confirmed against
binutils.  Until then refusing the directive is the honest behaviour: guessing
the condition would assemble the wrong branch silently, which is the defect the
report this one came out of describes.
