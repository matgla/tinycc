# Inline asm `movw r0, #:lower16:X` / `movt r0, #:upper16:X` is refused: "bad expression syntax [:]"

**Status:** ready to verify · **Severity:** rejects valid program · **Found:** 2026-12-13 (Sonnet review of `thumb_generate_opcode_for_data_processing`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The ARM operand parser hands `:lower16:` to the generic expression parser. The operator GNU as uses to build a
32-bit constant or address with `movw`/`movt` is not implemented.

## Reproducer
```c
#include <stdio.h>
// expect: 9030
__attribute__((noinline)) static int f(int a)
{
  int r;
  __asm__ volatile("movw %0, #:lower16:0x12345\n\t" "add %0, %0, %1" : "=&r"(r) : "r"(a) : "r2", "r3", "cc");
  return r;
}
int main(void) { printf("%d\n", f(1)); return 0; }
```
Judge verdict `error` at -O0 (`out/lower.c`): `bad expression syntax [:]`. The assembler does not
depend on the -O level. `out/v_halves.c` (a `movw`/`movt` pair over a constant and over `%c1` of a static variable) is
refused the same way. Assembled alone:

| source | armv8m-tcc | arm-none-eabi-as |
|---|---|---|
| `movw r0, #:lower16:0x12345` | error: bad expression syntax [:] | `f242 3045` |
| `movt r0, #:upper16:0x12345` | same error | `f2c0 0001` |
| `movw r0, #:lower16:ext` | same error | `f240 0000` + `R_ARM_THM_MOVW_ABS_NC ext` |
| `movt r0, #:upper16:ext` | same error | `f2c0 0000` + `R_ARM_THM_MOVT_ABS ext` |

## Root cause
Pass: none (inline assembler).
`source/backend/arch/arm/thumb/arm-thumb-asm.c:parse_operand` (1332): after `#` (1473-1477) it calls `asm_expr` directly (1478);
no `:lower16:` / `:upper16:` prefix is recognised (no match for either name in that file or `tccasm.c`).

Missing condition: the `:lower16:` and `:upper16:` operand prefixes must be accepted.

## Regression lock
`tests/ir_tests/1009_asm_movw_lower16_operator.c` (added with the fix, `test_qemu.py` at -O0/-O1/-O2/-Os): the
reproducer, a `movw`/`movt` pair over one constant, a half used as an ordinary immediate, the halves of a static
symbol's address with no offset, with `+4` and with `-8`, and plain `movw #0x2345` / `movt #0x1234`. On the base the
file does not compile at any level — `error: bad expression syntax [:]` — so `bench/basecheck.py` reports it as
`ERROR` rather than `FAIL`.

## Likely fix
Parse the prefix in `parse_operand` (movw goes through `thumb_generate_opcode_for_data_processing`, movt through
`thumb_movt_opcode`); for a constant take the half, for a symbol emit `R_ARM_THM_MOVW_ABS_NC` /
`R_ARM_THM_MOVT_ABS`.

## Fix (ready to verify)
`source/backend/arch/arm/thumb/arm-thumb-asm.c`:

- `parse_operand`: after `#` a `:lower16:` / `:upper16:` modifier is parsed (unknown name:
  `unknown operand modifier: expected ':lower16:' or ':upper16:'`). A constant is folded to the half it asks for, so
  the modifier works on any instruction taking an immediate (`add r0, r0, #:lower16:0x12340f00` → `#0xf00`), as in GAS.
- The half of a symbol keeps its symbol and is returned as a new operand type, `OP_IM32SYM`, so no other handler can
  silently encode it as the value `0`. What the instruction carries is the ELF REL addend — the constant part of the
  expression, the offset from the symbol, which `arm-link.c` decodes out of the immediate fields, adds to the symbol,
  and rewrites the half from; it must fit in the signed 16 bits those fields hold (GAS: same, "offset out of range").
- A symbol half is accepted only for `movw` / `mov` / `movt`. Which mnemonic is being assembled is now in
  `asm_instr_token`, set in `asm_opcode` after suffix and alias resolution, because the operand-kind gates elsewhere
  (`thumb_operand_is_immediate`) would not answer it: `add r0, r1, #:lower16:sym` is refused, not encoded as `add`.
- The MOVW is emitted through a new `th_movw()` (`source/backend/arch/arm/thumb/thop_mov.c`, `THOP_SHAPE_MOV_IMM_T4`
  only). `th_mov_imm()` prefers the MOV.W T3 for a value that also fits a modified immediate (`movw r0, #0xff00` →
  `f44f 407f`), and the T3 has no room for the addend the relocation rewrites. MOVT already had `th_movt()`.

Behaviour now (`arm-none-eabi-objdump -dr`):

| source | armv8m-tcc | arm-none-eabi-as |
|---|---|---|
| `movw r0, #:lower16:0x12345` | `f242 3045` | `f242 3045` |
| `movt r0, #:upper16:0x12345` | `f2c0 0001` | `f2c0 0001` |
| `movw r0, #:lower16:ext` | `f240 0000` + `R_ARM_THM_MOVW_ABS_NC ext` | same |
| `movt r0, #:upper16:ext` | `f2c0 0000` + `R_ARM_THM_MOVT_ABS ext` | same |
| `movw r0, #:lower16:ext-8` | `f64f 70f8` + the same relocation | `f64f 70f8` |

In QEMU the pair over a `static int target` builds `&target`, `&target + 4` and `&target - 8` exactly, at all four
-O levels. `make test` (19818 passed), golden IR, and the ASan/LSan suite pass; code size unchanged.

Not covered: `movw rD, #sym` without a modifier is still refused (`at least two operands expected`) —
`asm-symbolic-immediate-dropped-operand.md`. The unchecked operand kinds of the other data-processing mnemonics are
`asm-data-processing-operand-kind-unchecked.md` and `asm-math-opcode-operand-kind-unchecked.md`; `#:lower16:` on a
symbol is refused for them rather than mis-encoded.

**Fix complexity:** M
