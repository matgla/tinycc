# Inline asm `mla`/`umull`/... accept an immediate where a register belongs and encode its low bits as a register; `udf #70000` is truncated

**Status:** open · **Severity:** correctness (invalid asm accepted, wrong encoding emitted) · **Found:** 2026-12-09 (Sonnet review of `thumb_math_opcode`) · **Reported by:** Sonnet 5.5 (Claude Code) (finding), claude-opus-5-5 (verification)

## Summary
`thumb_math_opcode` passes `ops[i].reg` for all four operands without checking `ops[i].type`. `Operand`
(arm-thumb-asm.c:143-152) keeps `reg` in a union with the immediate's `ExprValue e`, so for `#imm` the "register" is the
low byte of the immediate, encoded into a 4-bit field: `mla r0, r1, r2, #5` silently becomes `mla r0, r1, r2, r5`,
`#17` becomes `r1`. GNU as rejects all of these ("ARM register expected"). In the same group, `thumb_process_control`
passes `udf #70000` to th_udf, which keeps the low 16 bits (`udf.w #0x1170`); GNU as: "immediate value out of range".
`thumb_movt_opcode` reads `ops[1].e.v` without checking that operand 1 is an immediate: `movt r0, r1` sets only the
low byte of `e.v` (the union), the rest is uninitialised stack, and it is rejected only because those bytes make the
value exceed 0xffff ("instruction cannot be encoded"); nothing guarantees that.

## Reproducer
No run: a host cannot build ARM inline asm and the defect is the encoding. Assembled with
`armv8m-tcc -ccompat -w -O0 -fno-pic -mno-sb-relative-got -mcpu=cortex-m33 -mthumb -mfloat-abi=soft -c`
of `void f(void){ __asm__("..."); }` (pack `out/p.c` is the umull one), then `arm-none-eabi-objdump -d`:

| source | tcc (every -O, the assembler does not depend on it) | arm-none-eabi-as |
|---|---|---|
| `mla r0, r1, r2, #5` | `fb01 5002  mla r0, r1, r2, r5` | Error: ARM register expected |
| `mla r0, r1, r2, #17` | `fb01 1002  mla r0, r1, r2, r1` | Error: ARM register expected |
| `mla r0, r1, #2, r3` | `fb01 3002  mla r0, r1, r2, r3` | Error: ARM register expected |
| `umull r0, r1, r2, #3` | `fba2 0103  umull r0, r1, r2, r3` | Error: ARM register expected |
| `udf #70000` | `f7f1 a170  udf.w #4464 @ 0x1170` | Error: immediate value out of range |
| `movt r0, r1` | error: instruction cannot be encoded (by chance, see above) | Error |

## Root cause
Pass: none (inline assembler).
- source/backend/arch/arm/thumb/arm-thumb-asm.c:3478-3509 `thumb_math_opcode`: after `nb_ops < 4` (3484) every case
  (3493-3505) uses `ops[0..3].reg` unchecked.
- arm-thumb-asm.c:3522 `thumb_movt_opcode`: `th_movt(ops[0].reg, ops[1].e.v)` with neither kind checked.
- arm-thumb-asm.c:3908 `thumb_process_control`: `th_udf(op.e.v, encoding)` with no 16-bit range check.
Missing condition: each operand used as a register must satisfy `thumb_operand_is_register(ops[i].type)` (movt's second
operand `thumb_operand_is_immediate`), and udf's immediate must be <= 0xffff.

## Regression lock
none

## Likely fix
In thumb_math_opcode loop over the four operands and `expect("register")` unless thumb_operand_is_register; in
thumb_movt_opcode check ops[0] register and ops[1] immediate; in thumb_process_control reject udf imm > 0xffff (and svc/bkpt > 0xff
if the table does not already).

**Fix complexity:** S
