# A 64-bit inline-asm input operand that is a value, not a constant, has only its low word loaded

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-05 (left open by the fix of [`asm-input-int64-immediate-loses-high-word.md`](asm-input-int64-immediate-loses-high-word.md), which pair-loads the constant operand only) · **Reported by:** Qwen3.8-Flash-Next

## Summary

The inline-asm lowering treats every register operand as one physical register, whatever the operand's
width. A 64-bit input that is a *value* — one in a register pair, or one in a spill slot — is loaded into
`op->reg` with a single `tcc_gen_mach_load_to_reg`; the register holding the operand's high word keeps
whatever the register allocation put there, often another operand's **low** word.

That is invisible as long as the operand is the only one and lands on the pair the value already lives in
(a lone `"r"` input of a register or spilled `long long` is right today, and so is a `"m"` operand, which
keeps the value in memory). It becomes wrong as soon as another operand takes `op->reg + 1`, or several
64-bit operands are allocated at once.

The mirror image is on the output side: the epilogue writes an operand back with
`tcc_gen_mach_store_from_reg` → `mach_writeback_dest` (arm-thumb-gen.c line 767), which moves one word
(`store_word_to_base` / `th_str_reg`) even when the destination's `MachineOperand` describes a pair
(`mop.u.reg.r1`; the epilogue itself looks at it at arm-thumb-asm.c line 645).

## Reproducer

Hosts (gcc -O2, clang) and tcc agree on `4294967302`; tcc gives the second value at every level:

```c
#include <stdio.h>
__attribute__((noinline)) long long f(long long v, long long w)
{
  long long o;
  asm volatile("" : "=r"(o) : "0"(v), "r"(w));
  return o + 1;
}
int main(void)
{
  printf("%lld\n", f(0x100000005LL, 0x200000007LL));
  return 0;
}
```

| level | output |
| --- | --- |
| hosts, expected | `4294967302` |
| tcc -O0, -O1, -O2, -Os | `30064771078` — the high word `7` is `w`'s low word |

-O0 code (`f`): the operand for `v` is assigned `r0` and gets `mov r0, r4` (its low word only); the
operand for `w` is assigned `r1` and gets `mov r1, r2` (`w`'s low word). `o` is then read as the pair
`(r0, r1)`: `(w.lo << 32) | v.lo`.

Two 64-bit operands, each with its own matching input (`o1` is `v`, `o2` is `w`; hosts give their sum
`12884901900`, tcc gives `38654705676` — the low word `C` is right, the high word is not):

```c
__attribute__((noinline)) long long two(long long v, long long w)
{
  long long o1, o2;
  asm volatile("" : "=r"(o1), "=r"(o2) : "0"(v), "1"(w));
  return o1 + o2;
}
```

## Root cause

backend/arch/arm/thumb/arm-thumb-asm.c:

- `asm_compute_constraints` (the `'r'` case) hands each operand exactly one register. Since the fix of
  [the constant case](asm-input-int64-immediate-loses-high-word.md) it reserves a *pair* for a 64-bit
  **constant** operand (`operand_needs_reg_pair` → `asm_operand_is_64bit_const`), but that predicate is
  deliberately limited to `VT_CONST` values: a register or spilled operand "names its own home", and the
  home it names here is only its low register.
- `asm_gen_code`'s prolog `loads[]` loop emits one load per operand (`dest_hi` is set only when
  `op->reg_pair`), so a 64-bit value operand contributes one word.
- The epilogue (lines 605-657) is the mirror image: `tcc_gen_mach_store_from_reg(op->reg, &mop)` moves one
  word.

Missing condition: an operand whose value is 64-bit needs the pair, and both words have to be moved between
the operand's registers and the value's own home — which the SSA allocator usually makes adjacent
(`source/ir/regalloc_scan.c` line 2071) but need not (the non-adjacent fallback is at line 2090).

## Regression lock

None. `tests/ir_tests/1001_asm_input_int64_immediate.c` covers the constant operand and, with
`runtime64`, the case where the operand's register *is* the value's pair; nothing pins the shape above.

## Likely fix

Extend `operand_needs_reg_pair` from "64-bit constant" to "64-bit value" (the operand's SValue is
`VT_LLONG` and its home is a pair or a spill slot), reserve the pair for it in the solver, and move both
words in the prolog — from the value's pair home, or two loads from its spill slot — and in the epilogue.
Where the value's home is already `(op->reg, op->reg+1)` nothing new is emitted: that is the shape that
works today, and the fix is what happens when it is not.

**Fix complexity:** L

## Second way: 64-bit constant input through a matching constraint narrows the output write-back
program from the local review pipeline (qwen3.8-flash-next + qwen4-35b-a3b), 2026-12-09

```c
#include <stdio.h>

__attribute__((noinline))
long long pair_out(long long v)
{
    long long r;
    __asm__ volatile ("mov %0, %1" : "=&r" (r) : "0" (0x100000002LL));
    return r + v;
}

__attribute__((noinline))
long long pair_out2(long long v)
{
    long long r, s;
    __asm__ volatile ("mov %0, %1\n\tmov %2, %3"
                      : "=&r" (r), "=&r" (s)
                      : "0" (v), "r" (0x300000004LL));
    return r + s;
}

int main(void)
{
    long long vals[4];
    int i;
    vals[0] = 1;
    vals[1] = 0x400000000LL + 2;
    vals[2] = 0x500000000LL;
    vals[3] = -0x600000000LL;
    for (i = 0; i < 4; i++) {
        long long a = pair_out(vals[i]);
        long long b = pair_out2(vals[i]);
        printf("%lld %lld\n", a, b);
    }
    return 0;
}
```

| level | output |
| --- | --- |
| hosts, expected | `4294967299 2\n21474836484 34359738372\n25769803778 42949672960\n-21474836478 -51539607552\n` (exit 0) |
| tcc -O0 | `4294967299 12884901892\n21474836484 30064771080\n25769803778 34359738377\n-21474836478 -8589934594\n` (exit 0) |

The judge stops at -O0; -O1/-O2/-Os were not compared. `TCC_DISABLE_PASS=arm-thumb-asm`, `ra:arm-thumb-asm`, `ssa:arm-thumb-asm`, `flat:arm-thumb-asm`, and every gated pass disabled all still give the same wrong -O0 output.

The front-end IR for `pair_out2` contains `VReg? <-- #12884901892` and adds the asm results; there is no IR after the suspect pass (`(none)`), `-dump-ir-passes=all` shows no visible change, and `irexec` blames no pass.

Missing condition here: the output write-back must use the 64-bit output operand's width; a matching 64-bit constant input that has been narrowed for code generation (arm-thumb-asm.c line 1026) must not reduce the store-back to one word.
