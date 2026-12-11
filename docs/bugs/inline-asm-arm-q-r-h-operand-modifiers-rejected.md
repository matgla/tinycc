# Inline asm `%Q0`, `%R0`, `%H0` (Arm 64-bit operand halves) are refused: "invalid operand reference after %"

**Status:** open · **Severity:** correctness (rejects valid code) · **Found:** 2026-12-08 (Sonnet review of `run_post_pipeline_passes`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
GCC for Arm names the halves of a 64-bit register operand with the modifiers `Q` (low word register), `R` (high
word register) and `H` (the second register of the pair). tcc's operand substitution knows only the generic (x86)
modifiers `c n b w h k q l P`, so any of the three makes the asm statement an error.

## Reproducer
```c
#include <stdio.h>
unsigned long long f(void)
{
  unsigned long long v;
  __asm__("mov %Q0, #5\n\tmov %R0, #1" : "=r"(v));
  return v;
}
unsigned g(unsigned long long x)
{
  unsigned r;
  __asm__("mov %0, %H1" : "=r"(r) : "r"(x));
  return r;
}
int main(void)
{
  printf("%llx %x\n", f(), g(0x700000003ULL));
  return 0;
}
```
| | result |
|---|---|
| arm-none-eabi-gcc -O1 -mcpu=cortex-m33 -mthumb -c | accepted: `f` is `mov.w r0, #5; mov.w r1, #1`, `g` is `mov r0, r1` (expected output `100000005 7`) |
| tcc -O0, -O1 | `qr.c:5: error: invalid operand reference after %`, same at line 11 |

The same text with plain `%0` / `%1` compiles. Original program: `function_pipeline__run_post_pipeline_passes/out/n.c`
(judge: `error`).

## Root cause
Pass: none (front end, inline asm operand substitution).
- source/frontend/tccasm.c:1756-1764 (`subst_asm_operands`) and 1816-1822 (`asm_check_operands`): the modifier
  letter list has no `Q`, `R`, `H`; the letter is then read as an operand name by `find_constraint`, which fails
  (1766-1767, 1823-1824).

Missing condition: the Arm target's operand modifiers must be accepted and substituted with the low / high register of
the operand's pair.

## Regression lock
none

## Likely fix
Accept `Q`, `R`, `H` under the Arm target in both lists and let the Arm `subst_asm_operand` print `op->reg` (low) or
the pair's second register (high). This needs 64-bit operands to really occupy a register pair: today they do not
(see `asm-input-int64-register-value-loses-high-word.md`, input and output side), so the two are best fixed together.

**Fix complexity:** M
