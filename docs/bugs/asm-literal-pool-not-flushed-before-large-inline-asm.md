# An inline asm body over ~1 KB stops with "literal pool out of range for LDR(T1)"

**Status:** open · **Severity:** internal compiler error · **Found:** 2026-12-07 (Sonnet review of `asm_parse_directive`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A constant loaded with a narrow `LDR (literal)` before an inline asm statement has its pool entry placed after
the asm. The pool flush budget is checked in `ot()` only, and the asm body is emitted without `ot()`, so its size
never counts. When the body is larger than the 1020-byte reach of `LDR(T1)`, the patch-up backstop in
`th_literal_pool_generate` raises an ICE. The asm is not even emitted in the dry run, so the dry-run layout does not
see it either.

## Reproducer
```c
unsigned f(unsigned a)
{
  unsigned s = a ^ 0x12345679u;
  __asm__ volatile("b 1f\n .space 1100\n1:");
  return s;
}
```
| | result |
|---|---|
| arm-none-eabi-gcc -mcpu=cortex-m33 -mthumb -O0 -c | accepted |
| clang --target=thumbv8m.main-none-eabi | accepted (movw/movt) |
| tcc -O0, -O1 | `error: compiler_error: literal pool out of range for LDR(T1) at 0x2: offset 1112 exceeds 1020 (pool at 0x45c). The flush budget in ot() let the pool drift too far from the load.` |

Original program: `tccasm__asm_parse_directive/out/pool.c` (`.space 5000` in a loop). With 5000 bytes
arm-none-eabi-gcc fails too (`Error: offset out of range`: GCC places its pool at the function end and does not
count `.space`), so the reduced program uses 1100-4000 bytes, where gcc accepts and tcc fails.

## Root cause
Pass: none (Thumb codegen, literal pool).
- source/ir/codegen.c:7224-7232: `TCCIR_OP_INLINE_ASM` calls `tcc_ir_codegen_inline_asm_ir` in the real pass only
  (`if (!is_dry_run)`), with no pool check before or after the body.
- source/backend/arch/arm/thumb/arm-thumb-emit.c:519-524: the only flush test, `th_pool_span_after(op.size)` in
  `ot()`, which the assembler's output does not go through.
- source/backend/arch/arm/thumb/arm-thumb-gen.c:3817-3822: the ICE.
Missing case: a pending literal pool before an inline asm body of unknown size.

## Regression lock
none

## Likely fix
Before emitting an inline asm body, flush the pending pool (in the dry run and the real pass alike), as for a
call or an IT block; the body's size is not known in advance. Or measure the assembled body and flush before it
when `th_pool_span_after(body_size)` would exceed the range (needs the dry run to count the body too).

**Fix complexity:** S
