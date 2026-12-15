# `.zero`, `.2byte`, `.4byte`, `.comm`, `.local`, `.equ` and other common GNU directives are unknown in the assembler

**Status:** ready to verify · **Severity:** rejects valid · **Found:** 2026-12-13 (Sonnet review of `asm_parse_directive`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
Common GNU directives (GCC emits `.zero`, `.comm`, `.local`, `.eabi_attribute`) have no token, so they are read as
instructions or labels and refused. `gcc -S` output cannot be assembled.

## Reproducer
`out/m.c`:

```c
// expect: 0
#include <stdio.h>
__asm__(".syntax unified\n"
        ".thumb\n"
        ".data\n"
        ".global tab\n"
        "tab: .zero 4\n"
        ".text\n");
extern unsigned char tab[];
int main(void)
{
  printf("%d\n", tab[3]);
  return 0;
}
```

GNU as accepts it (expected `0`). tcc: `error: known instruction expected`; judge: `error`. `.2byte`/`.4byte` on a `.s` file: `':' expected`.

Two more valid programs the judge gives `error` for, with the same message: `out/v_comm.c`
(`__asm__(".comm buf_v, 16, 4\n"); extern int buf_v[4];`) and `out/v_local.c` (`.local loc_v` before its label). Each
of these, alone in a `.s` file, is refused by `armv8m-tcc` and accepted by `arm-none-eabi-as -mcpu=cortex-m33`:
`.zero` `.2byte` `.4byte` `.comm` `.lcomm` `.local` `.equ` `.float` `.single` `.sleb128` `.octa` `.even` `.irp`
`.eabi_attribute` `.fnstart` `.ltorg` `.pool` `.inst` `.inst.n` `.thumb_set`.

Pass: none (integrated assembler), so the result does not depend on the -O level.

## Root cause
`source/frontend/tcctok.h` has no `DEF_ASMDIR` for them; `asm_parse_directive` has no case.

Missing condition: the GAS directives in common use are recognised.

## Regression lock
none

## Likely fix
Add the tokens: `.zero`, `.2byte`, `.4byte`, `.equ` as aliases of `.skip`, `.short`, `.long`, `.set`; `.comm`/`.lcomm` and
`.local` through the symbol code; `.eabi_attribute` and the unwind directives can be skipped to the end of the line. The
others one by one.

**Fix complexity:** M

## Fix (ready to verify)

- Problem: `source/frontend/tcctok.h` had no `DEF_ASMDIR` tokens for the common GAS
  directives and `asm_parse_directive()` had no cases for them, so every one of
  `.zero` `.2byte` `.4byte` `.comm` `.lcomm` `.local` `.equ` `.float` `.single`
  `.sleb128` `.octa` `.even` `.irp` `.eabi_attribute` `.fnstart` `.ltorg` `.pool`
  `.inst` `.inst.n` `.thumb_set` (plus the families `.fnend` `.save` `.setfp`
  `.cantunwind` `.inst.w`) was refused: `known instruction expected` in a `.s`
  file, and for `.2byte`/`.4byte` (a `.` followed by a digit) `':' expected`
  because the tokenizer read the run as a number. `gcc -S` output could not be
  assembled.
- Change: tokens added in `tcctok.h`; `next_nomacro_raw()` in `tccpp.c` now
  recognises a digit-leading run (`.2byte`, `.4byte`) as a directive token in
  asm mode when it names a known directive, and keeps the number path otherwise.
  `tccasm.c` gains the directives themselves: `.zero` joins the skip/align
  family; `.2byte`/`.4byte`/`.octa` emit 2/4/16-byte constants; `.sleb128`
  emits SLEB128; `.even` aligns to 2 bytes with optional fill; `.float`/
  `.single` store an IEEE-754 single (number text via `strtof`, otherwise the
  integer expression converted); `.equ` merges into `.set`; `.thumb_set` sets a
  symbol to an address with the Thumb bit and `STT_FUNC`; `.inst`/`.inst.n`/
  `.inst.w` emit a raw 4/2/4-byte constant; `.local` marks a symbol static;
  `.comm`/`.lcomm` allocate a `.bss` object of the given size/alignment and
  define the symbol; `.irp` collects its body to `.endr` and re-assembles it
  once per value with `\sym` substituted; `.eabi_attribute` and the unwind
  directives (`.fnstart` `.fnend` `.save` `.setfp` `.cantunwind`) skip to end
  of line; `.ltorg`/`.pool` are recognised no-ops (the backend keeps its own
  literal pool and emits `ldr Rt, =expr` literals inline).
- Test: tests/ir_tests/1008_asm_gas_directives_unknown.c — case 1 is the
  report's reproducer unchanged; the other cases exercise every listed
  directive and check the emitted bytes/symbols at runtime. On the unfixed
  compiler the file does not compile at all (the base refuses it at every
  level: `error: known instruction expected`, e.g. at the `.zero` and
  `.2byte` lines), so `bench/basecheck.py` reports `base: ERROR` rather than
  `base: FAIL` — the bug is a rejection of valid input, and `ERROR` at all
  four levels *is* the failure signal here. With the fix it passes at -O0/-O1/
  -O2/-Os.
- Code size: finish.py totals -O1 7291260 (+0), -O2 6215960 (+0), Os 6055194
  (+0); no function grew (the 3 "new" functions are the new test file's own,
  which the base CSV predates). The change is frontend-only.
- Not covered: `.8byte` and other digit-leading directives not in this
  report's list are still refused — sibling report
  `docs/bugs/asm-8byte-directive-unknown.md`. A leading sign in `.float`
  consumes only its operand, so an expression like `.float -3+4` is not folded
  (GAS would); a plain `.float -3` works. `.irp` substitutes one value set per
  directive instance as GAS does, but does not support the `.irpc` character
  variant, and nested `.irp`/`.rept` blocks hit the already-reported
  `docs/bugs/asm-nested-rept-endr-not-found.md` (body collection stops at the
  first `.endr`; my `.irp` collector has the same no-depth-count shape).

