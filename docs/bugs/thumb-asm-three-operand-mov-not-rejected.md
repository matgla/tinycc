# Inline-asm `mov` with a third operand is accepted and assembled from the wrong register (ARM Thumb backend, already wrong at -O0)

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-09 (local review pipeline) · **Reported by:** qwen4-35b-a3b (report, reproducer) + qwen3.8-flash-next (analysis)

## Summary

`three_op_mov()` in the reproducer writes the Thumb inline-asm template
`mov %[a], %[a]` / `mov %[out], %[a], %[b]`, i.e. a three-operand `mov`.
gcc and clang (via the non-asm `#else` branch, `out = a`) print `5 -3`;
`tcc -O0` on Cortex-M33 prints `9 4`, so the value written to `out` is the *third*
operand (`b`), not the first input. The third operand is therefore not silently
dropped as the program's comment assumes — a dropped third operand would have
produced the correct `5 -3`.

The defect is in the Thumb inline-asm assembler path, not in an optimization pass:
`tcc -O0` already differs from the agreeing hosts, so the judge verdict is `o0`
(the -O levels are not the cause), and `irexec` blames no pass. The frontend IR
dumps contain no IR for `three_op_mov` at all (the inline-asm body never becomes
IR), so no pass sees or changes the program's behaviour.

The wrong output being `b` in both calls shows that `ops[2]` reaches the encoder
and supplies the moved register, while the arity/operand-kind check that should
have rejected `mov Rd, Rm, Rs` is absent from the shown dispatch code. The exact
place where the three operands are turned into the emitted source register is in
code that is **not** in the supplied pack (`thumb_generate_opcode_for_data_processing`,
`process_operands`/`parse_operand`, `asm_parse_optional_shift`, and the operand
mapping / output write-back of `asm_gen_code`) — that must be read, and the
emitted encoding disassembled, before the fix is pinned down.

## Reproducer

```c
// target: thumb_data_processing_opcode - condition 3 - a third operand must be rejected, not silently dropped
#include <stdio.h>

__attribute__((noinline)) static int three_op_mov(int a, int b)
{
    int out;
#if defined(__arm__) || defined(__thumb__)
    __asm volatile("mov %[a], %[a]\n\t"
                   "mov %[out], %[a], %[b]\n\t"
                   : [out] "=&r"(out), [a] "+r"(a)
                   : [b] "r"(b)
                   : "cc");
#else
    out = a;
#endif
    return out;
}

int main(void)
{
    printf("%d %d\n", three_op_mov(5, 9), three_op_mov(-3, 4));
    return 0;
}
```

* correct (gcc, clang with ASan+UBSan; also what `tcc -O0` *should* print): `5 -3\n`, exit 0
* wrong: `tcc -O0` → `9 4\n`, exit 0
* verdict: `o0` — `tcc -O0` already differs from the hosts; the judge stopped at -O0, so -O1/-O2/-Os were not compared and no pass is implicated.
* `irexec`: first pass after which the IR behaves differently: **None**.

IR the passes start from (`-dump-ir`, "BEFORE OPTIMIZATIONS"): the dump has two
functions and neither is `three_op_mov` — the inline-asm body produced no IR. The
second function is `main`, whose whole IR is the two calls and the `printf`:

```
0001: PARAM0[call_1] #5
0002: PARAM1[call_1] #9
0003: CALL GlobalSym(1600) --> T0
0005: PARAM0[call_2] #-3
0006: PARAM1[call_2] #4
0007: CALL GlobalSym(1600) --> T1
0009: CALL GlobalSym(1552) --> VReg?
```

IR the pass leaves / IR after the pass irexec blames: none — no pass is blamed and
`-dump-ir-passes` showed no change ("the suspect pass changed nothing visible").

`TCC_DISABLE_PASS` runs, all still wrong (`9 4\n`):

* `TCC_DISABLE_PASS=arm-thumb-asm -O0` — still wrong
* `TCC_DISABLE_PASS=ra:arm-thumb-asm -O0` — still wrong
* `TCC_DISABLE_PASS=ssa:arm-thumb-asm -O0` — still wrong
* `TCC_DISABLE_PASS=flat:arm-thumb-asm -O0` — still wrong
* `TCC_DISABLE_PASS=<every gated pass> -O0` — still wrong

So **no pass name makes -O1 correct**: `asm_opcode`/the Thumb asm helpers are not
gated by `tcc_ir_opt_pass_disabled()`, and the miscompile is present with every
gated pass disabled and already at -O0.

A second program from the same loop, `r1_5.c`, prints `9 11 11\n` at -O0; only
that output is recorded, the source is not supplied.

## Root cause

`source/backend/arch/arm/thumb/arm-thumb-asm.c:thumb_data_processing_opcode`
(3709-3754; `TOK_ASM_mov` arrives here from `asm_opcode` case `TOK_ASM_mov`,
4229 → 4268).

The function collects up to three operands (`process_operands`, 3716) and errors
only when fewer than two are given (3717-3721); when two are given it duplicates
`ops[0]`/`ops[1]` into `ops[1]`/`ops[2]` (3722-3729), and with three it simply
forwards all of them to `thumb_generate_opcode_for_data_processing(token, shift,
ops)` at 3752. There is no per-mnemonic arity check, unlike
`thumb_vmov_opcode`, which rejects unsupported three-operand combinations at 3069.

Missing condition: a two-operand data-processing mnemonic such as `mov` must
reject a third operand instead of passing `ops[2]` on to the encoder.

What the pack does **not** show, and what must be checked there instead of guessing:

* `thumb_generate_opcode_for_data_processing` — the encoder that decides what
  `mov` with three operands actually emits (and whether it consults `shift` from
  `asm_parse_optional_shift`, 3730).
* `process_operands` / `parse_operand`, and the ARM operand-to-register mapping
  and output write-back in `asm_gen_code` (not in the pack; only the x86_64
  `parse_operand` signature is listed).

The observed value is `b` for both calls, so `ops[2]` ends up as the moved source
register rather than being discarded; which of the above not-shown places performs
that substitution has to be confirmed by reading
`thumb_generate_opcode_for_data_processing` and by disassembling the object `tcc
-O0` emits. The framework tools listed below do not print emitted encodings.

Checks of the supplied analysis against the evidence (it does not explain this hit):

* It never discusses the three-operand `mov` in the reproducer, nor that -O0 is
  already wrong, nor that the program has no IR for `three_op_mov`. None of its
  15 paths is this defect.
* Its IT-scope statements match the shown code (`thumb_conditional_scope =
  strlen(token_str)` at 1877; pre-dispatch decrement at 4175-4176), and its own
  conclusion is that the path is not a bug.
* Its Path 1 (`adr`) and Path 2 (`cbz`/`cbnz`) match the shown code (2042, 2046,
  3958, 4047) but are already open reports
  (`asm-backward-adr-ldr-label-addend-dropped.md`,
  `asm-cbz-forward-label-addend-dropped.md`), so they are not new; note that for
  *local* branch targets the addend is used (3949, `e.v + esym->st_value`), so the
  claim that `e.v` is only a provisional value does not hold for that branch.
* Its Paths 3, 8, 10, 11, 12 cite line ranges (`thumb_generate_opcode_for_data_processing`
  around 2340-2344, `constraint_priority` 691-733, the asm epilogue 623-677) that
  are not in the pack and cannot be verified here; the `teq` and `K`/`L` ones are
  already open reports.

## Regression lock

None.

## Likely fix

1. Add a per-mnemonic arity check in `thumb_data_processing_opcode` after
   `process_operands`: for mnemonics that take at most two operands, `tcc_error`
   when a third operand is present (the pattern `thumb_vmov_opcode` already uses at
   3069). Cost: small code, but it needs the list of legal three-operand
   data-processing forms so valid GAS spellings are not rejected, plus tests.
2. Alternatively push the rejection into `thumb_generate_opcode_for_data_processing`
   so an unsupported three-operand combination returns `{.size = 0}`, which
   `thumb_emit_opcode` already turns into "instruction cannot be encoded"
   (228-229). Cost: small, but requires auditing every `TOK_ASM_*` case it
   dispatches for the three-operand path.

Not verified (no compiler change made).

**Fix complexity:** M

## Missing evidence

* Source of `thumb_generate_opcode_for_data_processing`, `process_operands`,
  `parse_operand`, `asm_parse_optional_shift`, and the ARM `asm_gen_code`
  operand mapping / output write-back — not supplied, and no tool below shows them
  or the emitted instruction encodings; the file itself plus a disassembly of the
  `tcc -O0` output would give it. `-dump-ir`, `-dump-ir-passes`, `irexec`,
  `TCC_IR_VERIFY` and the `armv8m` unit tests cannot: the inline-asm body never
  reaches the IR, and `ir_eval.h` interprets straight-line IR without asm.
* Per-line coverage of the target function for this run (which lines ran) — not
  supplied; the judge's `missed` verdict would report it, but the judge stopped at
  -O0 with an `o0` verdict.
* Source of `r1_5.c` (only its `{"O0": "9 11 11\n"}` output is recorded).
* Behaviour at -O1/-O2/-Os — not compared, the judge stops at -O0.

## Full program

```c
// target: thumb_data_processing_opcode - condition 3 - a third operand must be rejected, not silently dropped
#include <stdio.h>

__attribute__((noinline)) static int three_op_mov(int a, int b)
{
    int out;
#if defined(__arm__) || defined(__thumb__)
    __asm volatile("mov %[a], %[a]\n\t"
                   "mov %[out], %[a], %[b]\n\t"
                   : [out] "=&r"(out), [a] "+r"(a)
                   : [b] "r"(b)
                   : "cc");
#else
    out = a;
#endif
    return out;
}

int main(void)
{
    printf("%d %d\n", three_op_mov(5, 9), three_op_mov(-3, 4));
    return 0;
}
```
