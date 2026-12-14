# Inline asm immediate with a symbol defined later is silently dropped: `add r0, r1, #SYM` becomes `add r0, r1`, `ldr r0, [r1, #SYM]` becomes `ldr r0, [r1]`

**Status:** open · **Severity:** correctness (miscompile, wrong at -O0) · **Found:** 2026-12-13 (Sonnet review of `thumb_generate_opcode_for_data_processing`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`parse_operand` returns false for an immediate that still carries a symbol (a later `.set`, or an external name). The
operand is consumed but not counted, so `thumb_data_processing_opcode` sees two operands and takes its implicit
destination path: `ops = {r0, r0, r1}`. The load/store parser does not look at the return value at all and encodes
the operand's `e.v`, which is 0. (`.set a, b` with `b` defined later is another defect:
`asm-set-to-later-label-evaluates-to-zero.md`.)

## Reproducer
```c
#include <stdio.h>
// expect: 15
__attribute__((noinline)) static int f(int a)
{
  int r;
  __asm__ volatile("add %0, %1, #FWD_K\n\t" ".set FWD_K, 5" : "=&r"(r) : "r"(a) : "r2", "r3", "cc");
  return r;
}
int main(void) { printf("%d\n", f(10)); return 0; }
```
Program `out/fwdset.c`, judge verdict `o0`: expected `15`, tcc prints `20` (10 + 10) at -O0, -O1, -O2 and -Os.

`out/v_fwdldr.c` (memory offset), judge verdict `o0`: expected `33`, tcc prints `11` at -O0, -O1, -O2 and -Os.
```c
#include <stdio.h>
// expect: 33
static int tab[3] = {11, 22, 33};
__attribute__((noinline)) static int f(int *p)
{
  int r;
  __asm__ volatile("ldr %0, [%1, #FWD_O]\n\t" ".set FWD_O, 8" : "=r"(r) : "r"(p) : "memory");
  return r;
}
int main(void) { printf("%d\n", f(tab)); return 0; }
```

| source (`.set FOO, 5` after it; 8 for the memory forms) | armv8m-tcc | arm-none-eabi-as |
|---|---|---|
| `add r0, r1, #FOO` | `add r0, r1` | `add.w r0, r1, #5` |
| `sub r0, r1, #FOO` | `sub.w r0, r0, r1` | `sub.w r0, r1, #5` |
| `and r0, r1, #FOO` | `and.w r0, r0, r1` | `and.w r0, r1, #5` |
| `cmp r0, #FOO` | error: at least two operands expected | `cmp.w r0, #5` |
| `mov r0, #FOO` | error: at least two operands expected | `mov.w r0, #5` |
| `ldr r0, [r1, #FOO]`, also `str`, `ldrb`, `strb` | `ldr r0, [r1, #0]` | `ldr.w r0, [r1, #8]` |
| `ldr r0, [r1], #FOO` | `ldr r0, [r1, #0]` (no writeback) | `ldr.w r0, [r1], #8` |
| `ldrd r0, r2, [r1, #FOO]`, `ldrex r0, [r1, #FOO]` | offset 0 | offset 8 |
| `svc #FOO` | error: one operand expected | `svc 3` (FOO = 3) |

`add r0, r1, #undefined_name` and `ldr r0, [r1, #undefined_name]` are accepted the same way (no diagnostic, no
relocation); GNU as refuses both.

## Root cause
Pass: none (inline assembler).
- `source/backend/arch/arm/thumb/arm-thumb-asm.c:parse_operand` (1482-1492): `if (op->e.sym) return false;`.
- same file, `process_operands` (1897) / `thumb_data_processing_opcode` (3769-3782): the short count is read as the
  two-operand form.
- same file, `thumb_single_memory_transfer_opcode` (2663): the return value of `parse_operand(s1, &ops[2])` is ignored;
  `ops[2]` is `OP_IM32` with the unresolved expression's value 0.

Missing condition: an immediate whose value is not known when the instruction is encoded must be refused (or fixed up
later), never dropped from the operand list.

## Regression lock
none

## Likely fix
In `parse_operand` itself (so every caller is covered; check that none relies on the false return) error out on an operand with `e.sym` set. Full GAS
behaviour (patch the immediate once the symbol is known) is a larger change.

**Fix complexity:** S
