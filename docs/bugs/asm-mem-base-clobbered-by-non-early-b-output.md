# Inline asm `"m"` memory operand can be read through a register that a non-early-clobber output overwrites (wrong value at -O0)

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-09 (local review pipeline) · **Reported by:** qwen4-35b-a3b (report, reproducer) + qwen3.8-flash-next (analysis)

## Summary

`r1_4.c` puts a pointer in `rbx` via a register variable, passes `*p` as an `"m"` memory input and an `int` as a plain (non-early-clobber) `"=b"` output. The agreeing hosts (gcc, clang +ASan/UBSan) print `16` (`out = arr[2] = 9`, `loaded = *p = arr[0] = 7`). tcc at -O0 prints `18` (`= 9 + 9`, i.e. `arr[2]` counted twice), which is consistent with the memory operand being evaluated through the register the output was allocated to; the generated code was not dumped, so the exact mechanism is not confirmed. The wrong value appears already at -O0, so the judge stops there with an o0-style result: the IR optimization passes are not the cause, and the defect sits in the x86_64 backend constraint solver (`asm_compute_constraints`), not in any pass. Two caveats in the evidence: (1) the tool-error log shows the ARM (YasOS/mps2-an505) build of the same program failing to compile with `unknown constraint 'b'`, so the `18` output and the compile-error runs come from different targets and were not reconciled; (2) a second hit in the loop, `r1_3.c`, prints `2032308248` at O0, but no source for it was provided and it is not analyzed here.

## Reproducer

```c
// target: asm_compute_constraints - condition 10 - a non-early output must not alias a live memory base
#include <stdio.h>

__attribute__((noinline))
int f_plain_base(int *arr)
{
    register int *p asm("rbx");
    int out;
    int loaded;

    p = arr;

    __asm__ volatile ("movl %2, %0\n\t"
                      "movl %3, %1"
                      : "=b"(out), "=r"(loaded)
                      : "r"(arr[2]), "m"(*p)
                      : "memory");

    return out + loaded;
}

int main(void)
{
    int arr[4] = {7, 8, 9, 10};
    printf("%d\n", f_plain_base(arr));
    return 0;
}
```

-O level: the judge stops at -O0 (the program is already wrong there; -O1/-O2/-Os were not compared).

- Correct (gcc, clang with ASan/UBSan): `16\n` (exit 0). tcc -O0 is **not** the wrong one: it already differs from the agreeing hosts, so this is an o0 verdict, not a pass regression.
- Wrong: tcc -O0 `18\n` (exit 0).
- IR the pass sees / leaves: none. The front-end IR dump and the "IR after the pass" dump are both `(none)`, and `-dump-ir-passes` shows the suspect pass changing nothing visible or having no dump. This is expected: irexec counts asm programs as unsupported, so it blames no pass (`irexec: None`), and this defect is in backend codegen, which has no IR dump.
- `TCC_DISABLE_PASS` runs: no pass makes -O1 correct. `x86_64-asm`, `ra`, `ssa`, `flat`, and every gated pass disabled all end in `compile error` (the program does not compile on the target those runs used — see the ARM `unknown constraint 'b'` error), so no pass was isolated. This is consistent with the o0 verdict: no pass is involved.

## Root cause

`source/backend/arch/x86_64/x86_64-asm.c`, `asm_compute_constraints`. The memory-address materialization guard at line 1510 (`if (j < nb_outputs || c == 'm' || c == 'o' || c == 'V')`) is entered for the `"m"` operand, but the inner test at lines 1512–1514 only materializes the address when the base is a `VT_LLOCAL` spilled slot or a `VT_LVAL` whose base is clobbered or is `TREG_R10`/`TREG_R11`. It does not consult `regs_allocated[base]`, and the specific-register output allocation at lines 1446–1452 only checks `is_reg_allocated()` (clobbers and already-allocated operands), not whether the register is a memory operand's base. The `"=b"` output therefore takes `rbx` (marked `REG_OUT_MASK` at line 1482), and the `"m"(*p)` operand is left unmaterialized on the same base register.

Missing condition: the address-materialization test at line 1513 must also fire when the memory operand's base register is allocated to an output (`(op->vt->r & VT_LVAL) && regs_allocated[base] & REG_OUT_MASK`), or the output allocation at line 1450 must exclude registers that are memory-operand bases.

What the evidence does **not** show and must be checked: whether the front end lowers `"m"(*p)` with `p` a register variable to `op->vt->r` as a `VT_LVAL` memory lvalue with base `== TREG_RBX` (the reviewer's Path 5 assumption) or as something else (e.g. `VT_LLOCAL`) — the IR dump is empty, so the operand's actual encoding is unconfirmed; and `asm_gen_code` (not shown) for the emission order of the output store versus the memory load, which determines whether the observed `18` arises exactly this way.

## Regression lock

None.

## Likely fix

1. Extend the guard at lines 1512–1514 to also enter the materialization branch when the operand is a `VT_LVAL` whose base register is allocated (`regs_allocated[base] & (REG_OUT_MASK | REG_IN_MASK)`), forcing the address into a spare register via the existing `reg_found1` path. Cost: a few lines inside the shown function; needs a check that the front end actually encodes the base register in `op->vt->r` for register-variable memory operands.
2. Alternatively, pre-scan all memory operands before the allocation loop and reserve their base registers (add them to `regs_allocated` with the output mask, or reject at line 1450 with `tcc_error`). Cost: a new pre-pass in the same function, plus a user-visible diagnostic change; more invasive and can turn working programs into hard errors.

Not verified (no compiler change made).

**Fix complexity:** S

## Missing evidence

- The front-end IR of `f_plain_base`, specifically the `op->vt->r` encoding of the `"m"(*p)` operand (is the base `TREG_RBX` visible as `VT_LVAL`, or is it `VT_LLOCAL`?). The judge's `--ir-dump` and `TCC_IR_EXEC_DUMP=1` would give it, but both dumps in the evidence are `(none)` and irexec counts asm as unsupported, so no tool in the list currently produces the operand lowering for this target.
- Reconciliation of `tcc -O0 → 18` with the ARM build's `unknown constraint 'b'` compile error: which target/compiler produced which output. A `scripts/review_pipeline.py eval` run on a target that compiles the program (x86_64, where constraint `'b'` is supported per `constraint_priority` line 1217) would settle it; the only tool-error log provided is the ARM YasOS build.
- The generated assembly for `f_plain_base` (operand substitution and instruction order), to confirm the mechanism behind `18 = 9 + 9`. No dump in the evidence shows it; no listed tool produces backend asm.
- The source of `r1_3.c` (second hit, O0 `2032308248`). Not provided; no tool reconstructs it.

## Full program

```c
// target: asm_compute_constraints - condition 10 - a non-early output must not alias a live memory base
#include <stdio.h>

__attribute__((noinline))
int f_plain_base(int *arr)
{
    register int *p asm("rbx");
    int out;
    int loaded;

    p = arr;

    __asm__ volatile ("movl %2, %0\n\t"
                      "movl %3, %1"
                      : "=b"(out), "=r"(loaded)
                      : "r"(arr[2]), "m"(*p)
                      : "memory");

    return out + loaded;
}

int main(void)
{
    int arr[4] = {7, 8, 9, 10};
    printf("%d\n", f_plain_base(arr));
    return 0;
}
```

## Second way

(Sonnet review of `asm_check_constraints` group, x86_64-asm.c, 2026-12-10; Sonnet 5.5 (Claude Code) (program),
claude-opus-5-5 (verification, disassembly).)

The `"m"` operand's base register is also given to a plain `"r"` input, or to an early-clobber `"=&r"` output, with
no register variable and no specific-register constraint involved. The input load (or the output's first write)
overwrites the pointer and the template dereferences the wrong value: a segfault at every level.

```c
#include <stdio.h>
__attribute__((noinline)) long g4(long a, long b, signed char *p, short *q) {
  long r1, r2;
  __asm__("mov %2,%0\n add %3,%0\n movsbq %4,%1\n add %1,%0\n movswq %5,%1\n add %1,%0\n"
          : "=&r"(r1), "=&r"(r2)
          : "r"(a), "r"(b), "m"(*p), "m"(*q));
  return r1;
}
int main(void){ signed char c = -3; short s = -1000; printf("%ld\n", g4(1,2,&c,&s)); return 0; }
```
(out/i2.c)

| | output |
|---|---|
| gcc -O2, clang -O2, clang ASan/UBSan | `-1000` |
| x86_64-tcc -O0, -O2 | rc 139 (segfault), no output |

Judge verdict `o0`; -O2 run with `tcc_run_x86`. At -O0 `p` arrives in rdx; the input loads end with
`mov %rsi,%rdx` (the value of `a`) and the template's `movsbq (%rdx),%rcx` reads address 1.

Early-clobber output, no `"r"` input (out/j1.c, hosts `-1003`, tcc rc 139 at -O0 and -O2):
`__asm__("movsbq %1,%0\n movswq %2,%%rax\n add %%rax,%0" : "=&r"(r1) : "m"(*p), "m"(*q) : "rax");` — `q`'s base is
rcx and `r1` is also given rcx: `movsbq (%rdx),%rcx` then `movswq (%rcx),%rax`.
The pack's out/i1.c, e2.c, e3.c, e4.c (seven `"r"` inputs and `"m"` operands) crash the same way (i1.c: `p` loaded
into rdi, then rdi reloaded with an input, `movsbq (%rdi),%rcx`).

Same missing condition as the main report: `asm_compute_constraints` (source/backend/arch/x86_64/x86_64-asm.c, the
`'m'` case near line 1510) neither reserves the base register of a memory operand nor materializes the address when
another operand has been given that register; here the register goes to an `"r"` input (case `'r'`,
`is_reg_free_any`) or an early-clobber output instead of a specific-register output. Since memory operands are
handled last (priority order), the fix needs the bases marked before the register operands are allocated.

## Second way

Second way to `asm-mem-base-clobbered-by-non-early-b-output.md`: there an `"=b"` output takes the memory operand's base
register; here an ordinary `"r"` input does, with no register variable and no fixed-register constraint.

```c
#include <stdio.h>
__attribute__((noinline)) long viaasm(long a, long *p) {
  long r;
  __asm__("movq %1, %0\n\taddq %2, %0" : "=&r"(r) : "m"(*p), "r"(a));
  return r;
}
int main(void){ long v=40; printf("%ld\n", viaasm(2,&v)); return 0;}
```

| build | output |
|---|---|
| gcc -O2, clang -O2, clang ASan/UBSan (judge) | `42` |
| x86_64-tcc -O0, -O1, -O2, -Os | SIGSEGV (exit 139) |

Judge: `o0` (out/f3.c, which also holds three correct functions; reduced to out/f4.c). Code at -O0 (`x86_64-tcc -ccompat -O0 -c`):

```
mov  %rdi,%rax        ; a
mov  %rsi,%rcx        ; p: the base of "m"(*p)
mov  %rax,%rcx        ; the "r"(a) input is loaded into rcx, over p
mov  (%rcx),%rax      ; %1 = (%rcx) now dereferences a == 2
add  %rcx,%rax
```

Root cause (read from the disassembly and `source/backend/arch/x86_64/x86_64-asm.c`, `asm_compute_constraints`):
the `'m'` case at lines 1503-1526 moves the address into a fresh register only when the base is `VT_LLOCAL`, a clobbered
register, r10 or r11; the input `'r'` allocation does not exclude a register that is the base of a memory operand, so
the input gets rcx and asm_gen_code loads it before the asm text uses `(%rcx)`. No pass is involved (wrong at -O0).

Missing condition: a register allocated to any input or output operand must not be the base of a memory operand that
is not materialized (the same check the first report asks for outputs, extended to inputs).

**Fix complexity:** S
