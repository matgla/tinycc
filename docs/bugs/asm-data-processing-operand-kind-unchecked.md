# Inline asm data-processing ops accept wrong operand kinds: `sdiv r0, r0, #3` divides by r3, `sub r0, r1, s0` becomes `sxtb`

**Status:** open · **Severity:** correctness (invalid asm accepted, wrong encoding emitted) · **Found:** 2026-12-13 (Sonnet review of `thumb_generate_opcode_for_data_processing`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
Several cases read `ops[i].reg` or `ops[i].e.v` without testing the operand kind, and two cases fall through into the
next one when the third operand is neither register nor immediate. `asm-math-opcode-operand-kind-unchecked.md` covers
the same condition in other functions only (thumb_math_opcode, thumb_movt_opcode, thumb_process_control), and
`thumb-asm-three-operand-mov-not-rejected.md` covers a surplus third operand.

## Reproducer
The program is one GNU as rejects; the stated output is what the written instruction means.
```c
#include <stdio.h>
// expect: 4
__attribute__((noinline)) static int f(int a)
{
  int r;
  __asm__ volatile("mov %0, %1\n\t" "sdiv %0, %0, #3" : "=&r"(r) : "r"(a) : "r2", "r3", "cc");
  return r;
}
int main(void) { printf("%d\n", f(12)); return 0; }
```
`out/nonreg.c`, judge verdict `o0`: `tcc` prints `0` at -O0, -O1, -O2 and -Os (it emitted `sdiv rD, rD, r3`).

| source | armv8m-tcc | arm-none-eabi-as |
|---|---|---|
| `sdiv r0, r1, #4` | `sdiv r0, r1, r4` | Error: garbage following instruction |
| `clz r0, #4` | `clz r0, r4` | Error: ARM register expected |
| `rbit r0, #3` | `rbit r0, r3` | Error: ARM register expected |
| `uadd8 r0, r1, #2` | `uadd8 r0, r1, r2` | Error: ARM register expected |
| `sxtb r0, #3`, `rev r0, #2` | `sxtb r0, r3`, `rev r0, r2` | Error: ARM register expected |
| `sdiv r0, r1, pc` / `sdiv r0, r1, sp` | accepted (`fb91 f0ff`, `fb91 f0fd`) | Error: r15 / r13 not allowed here |
| `clz r0, sp` / `mul r0, sp, r1` | accepted | Error: r13 not allowed here |
| `sub r0, r1, s0` | `sxtb r1, r0` | Error: undefined symbol s0 used as an immediate value |
| `mul r0, r1, r2, lsl #1` | accepted, shift ignored | Error: garbage following instruction |
| `bfc r0, #4, r3` | `bfc r0, #4, #3` | Error: constant expression required |
| `bfc r0, #28, #8` | accepted, msb wraps (`f36f 7003`) | Error: bit-field extends past end of register |

## Root cause
Pass: none (inline assembler). `source/backend/arch/arm/thumb/arm-thumb-asm.c:thumb_generate_opcode_for_data_processing`:
- 2325-2334 (sdiv, rbit, rev, rev16, revsh), 2389-2392 (sxtb, sxth), 2399-2410 (udiv, uadd8, usub8, sel, uxtb, uxth):
  no operand-kind test.
- 2212: clz tests `ops[0]` and `ops[1]` but encodes `ops[1]` and `ops[2]`.
- 2306: bfc uses `&&`, so one immediate is enough; `th_bfc` does not range-check lsb + width.
- 2313-2326: mul and sdiv never look at `shift`.
- 2378-2390: `sub` with another operand kind falls through into `sxtb`. `add` falls into `bic` and `cmn` into `eor` the
  same way; those two end in size 0 ("instruction cannot be encoded"), so only `sub` emits wrong code.

Missing condition: each case must verify the kind of every operand it encodes (and refuse SP/PC where the instruction does), and no case may run into the next.

## Regression lock
none

## Likely fix
`expect("register")` helpers for the register-only cases, `||` for bfc plus a range check, `break` + error after the
add/cmn/sub cases.

**Fix complexity:** S
