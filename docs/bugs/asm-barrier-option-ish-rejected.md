# Inline asm `dmb ish` / `dmb st` / `dsb ishst` is rejected: only `sy` is recognised as a barrier option

**Status:** ready to verify · **Severity:** correctness (valid asm rejected) · **Found:** 2026-12-09 (Sonnet review of `thumb_dsb_opcode`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
GNU as accepts `dmb ish`, `dmb st`, `dsb ishst`, ... (and `#15`). tcc only consumes the token `sy`/`SY`; any other
option stays in the token stream and the statement fails with "end of line expected". The encoders also always use
option 0xf, so even `dmb #15` is rejected.

## Reproducer
`out/dmb_ish.c` (stated output `42`), judge verdict `error` at -O0:
```c
#include <stdio.h>
__attribute__((noinline)) int f(int x)
{
  __asm__ volatile("dmb ish" ::: "memory");
  return x + 1;
}
int main(void) { printf("%d\n", f(41)); return 0; }
// expect: 42
```

| | output |
|---|---|
| expected | `42` |
| tcc -O0 | `dmb_ish.c:6: error: end of line expected` |

arm-none-eabi-as: `dmb ish` -> f3bf 8f5b, `dsb ishst` -> f3bf 8f4a, `dmb #15` -> f3bf 8f5f; tcc rejects all three
("end of line expected").

## Root cause
Pass: none (inline assembler).
source/backend/arch/arm/thumb/arm-thumb-asm.c:1990 and 2010: `strcmp(target, "sy") == 0 || "SY"`; the option is
hard-wired to `fullsystem = 0xf` (1987, 2008).
Missing condition: every architected option name (st, ish, ishst, nsh, nshst, osh, oshst) and a numeric option must be
parsed and passed to th_dmb/th_dsb/th_isb.

## Regression lock
none.

## Likely fix
Table of option names to values, parse by name or `#imm`; shared with the numeric-option fix (asm-barrier-numeric-option-segfault.md).

**Fix complexity:** S

## Fix (ready to verify)

- Problem: `thumb_synchronization_barrier_opcode` and `thumb_dsb_opcode` (source/backend/arch/arm/thumb/arm-thumb-asm.c)
  consumed only the option token `sy`/`SY` and hard-wired the option to `0xf`; any other architected option name
  (`dmb ish`, `dsb ishst`, `dmb st`, ...) stayed in the token stream and the statement failed with
  "end of line expected".
- Change: a table of the eight architected barrier option names -- sy/st/ish/ishst/nsh/nshst/osh/oshst, matched
  case-insensitively with the file's existing `mc_ieq` -- with values verified against arm-none-eabi-as
  (`dmb ish` -> f3bf 8f5b, `dsb ishst` -> f3bf 8f4a, `dmb st` -> f3bf 8f5e, `dmb nsh` -> f3bf 8f57,
  `dmb osh` -> f3bf 8f53, `dsb nshst` -> f3bf 8f46, ...), parsed by a new `thumb_barrier_option()` used by both
  dmb/dsb/isb, which passes the option to th_dmb/th_dsb/th_isb instead of the constant 0xf. No option still encodes
  as sy (0xf). Only identifier tokens are stringified: a numeric option keeps the value-token path the sibling
  numeric-option fix added (parse_operand, range-checked 0..15), and any other token is left in the stream for the
  end-of-line check, so no token reaches `get_tok_str(tok, NULL)` through a NULL CValue -- the `dmb 15`/`isb 15`
  segfault is gone either way.
- Test: tests/ir_tests/1007_asm_barrier_option_names.c -- the report's `dmb ish` reproducer unchanged as case 1,
  plus dsb ishst / dmb st / dmb SY / bare dmb / isb sy as neighbours. Fails on the unfixed compiler at
  -O0/-O1/-O2/-Os: the base rejects the file with `1007_asm_barrier_option_names.c:16: error: end of line expected`
  (line 16 is the reproducer), so basecheck shows `base: ERROR` (compile failure) at every level rather than
  `base: FAIL` -- its base_failed flag only tracks output mismatches, and finish.py's "NOT FAILING ON THE BASE"
  line is that artifact; the base plainly does not build the test. The fixed compiler PASSes at all four levels.
- Code size: finish.py -- -O1 7289802 -> 7289802 (+0), -O2 6214502 -> 6214502 (+0), -Os 6053738 -> 6053738 (+0);
  no function grew (the 7 "new" functions are the new test's own). IR suite 19792 passed / 201 skipped / 2 xfailed;
  ASan + LSan suite 19717 passed / 265 skipped / 2 xfailed; golden IR ok.
- Not covered: the `#imm` form (`dmb #15`) is still not assembled. A bare numeric option (`isb 15`, `dsb 15`,
  `dmb 15`) is: this patch was written before docs/bugs/asm-barrier-numeric-option-segfault.md landed, and the merge
  keeps that fix's value-token path (parse_operand, range-checked 0..15), so both forms go through the one
  `thumb_barrier_option`. The same hazard in `thumb_cps_opcode` (`cpsid 1`) is that report's, untouched here. Also
  note: `isb` with a non-sy name (`isb ish`) is now accepted and encoded, per this report's missing condition
  ("parsed and passed to th_dmb/th_dsb/th_isb"), while GNU as rejects it.

**Fix complexity:** S
