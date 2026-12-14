# Inline-asm `adr` to a forward same-section label is emitted with a wrong PC-relative immediate (miscompile, wrong at -O0)

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-09 (local review pipeline) · **Reported by:** qwen4-35b-a3b (report, reproducer) + qwen3.8-flash-next (analysis)

## Summary
`adr_forward_diff()` runs two `adr` instructions against the same local label `.Fwd`: one *before* the `.Fwd:` line (forward reference) and one *after* it. GCC/clang assemble both to the label's address so `a == b` and the program prints `1`. This fork's backend emits the forward `adr` with a value that does not match the later `adr`, so `a != b` and the program prints `0`. The defect is wrong at `-O0` and survives disabling every gated IR pass, and `irexec` blames no pass: the frontend IR is unaffected because the `adr` side effects are emitted directly by the backend and never appear in the IR. This is a backend inline-asm code-generation bug in the Thumb `adr` encoder, not an SSA/IR optimization bug, and it is distinct from the open `adr`/`ldr` *addend-drop* report (the program uses a bare forward label, no `+N`).

## Reproducer
Full source in `## Full program`. Compile `r2_5.c` for ARM Thumb-2 (Cortex-M33 under QEMU).

- Correct (`gcc -O2`, `clang -O2`, `clang` ASan+UBSan): prints `1\n`, exit 0.
- **tcc `-O0`: prints `0\n`, exit 0 — wrong.** The judge stops at `-O0`, so `-O1/-O2/-Os` were not compared. This is an **o0** verdict: `-O0` already differs from the agreeing hosts, so the `-O` passes are not the cause.

IR the passes start from (`-dump-ir`, "BEFORE OPTIMIZATIONS"; sections are unnamed — by body this is `adr_forward_diff`, function 1 of the file):

```
0000: V0 <-- #0 [ASSIGN]     // int a = 0
0001: V1 <-- #0 [ASSIGN]     // int b = 0
0003: V0 <--                 // a := inline-asm output ("=&r")
0004: V1 <--                 // b := inline-asm output ("=&r")
0005: CMP V0,V1
0006: T0 <-- (cond=0x94)    // a == b
0007: RETURNVALUE T0
```

The `adr %0, .Fwd` / `adr %1, .Fwd` machine effects are **not** in this IR — lines 0003/0004 are empty-RHS assignments fed by the asm output registers; the actual PC-relative immediates are produced by the backend's inline-asm emitter. `irexec` reports `None` (no pass changes the IR's behaviour), and `-dump-ir-passes=all` shows the suspect pass changed nothing / has no dump. So there is **no suspect pass**: the IR is identical before and after every pass, and the defective value exists only in the emitted machine code.

Pass-disable runs (all `-O0`, still `0\n`): `arm-thumb-asm`; `ra,arm-thumb-asm`; `ssa,arm-thumb-asm`; `flat,arm-thumb-asm`; and `<every gated pass>`. No gated pass — and no combination — makes `-O0` correct, confirming the cause is in the non-gatable codegen path (the Thumb `adr` encoder), which runs regardless of `-O` level.

## Root cause
`source/backend/arch/arm/thumb/arm-thumb-asm.c`, function `thumb_adr_opcode` (line 2017), reached from `asm_opcode` at 4269–4270 (`case TOK_ASM_adr:`). The function chooses local vs. external with `if (asm_sym_here(esym))` (2039): the local branch computes `jump_addr = esym->st_value - aligned_ind - 4` (2042); the external branch emits `R_ARM_THM_ALU_PREL_11_0` and uses `jump_addr = e.v` (2046–2048). In the reproducer the first `adr %0, .Fwd` names `.Fwd` *before* the `.Fwd:` line, yet its emitted immediate does not match the `adr %1, .Fwd` assembled after the label (hence `0`), so the forward reference never receives the label's real PC-relative offset.

Missing condition: the local-symbol path must only be taken when `.Fwd` is already defined at a known value in `cur_text_section`; a not-yet-defined (forward) same-section label must take the relocation/backpatch path so the `adr` immediate equals the label's final offset.

The deciding fact is **not in the pack and must not be guessed**: what `asm_sym_here` actually tests for a forward local label, how that label's `Sym`/`ElfSym` (`s->c`, `st_value`, `st_shndx`) is initialized before its `name:` line (note `elfsym()` returns `NULL` when `s->c <= 0`, and `s->c < 0` is documented as "being defined"), and whether tcc's linker/fixup resolves `R_ARM_THM_ALU_PREL_11_0` for a same-section local symbol — all live in `asm_sym_here` and the asm-label / relocation-resolution code (`source/frontend/tccasm.c` plus the ARM relocation fixup), none of which is shown. Those must be checked to decide whether the bug is an over-permissive `asm_sym_here` (local path taken with an undefined `st_value`) or an unresolved same-section forward relocation. (The reviewer's Path 5 — a dropped `+N` addend on an *already-defined* local label — does not match this reproducer: the program uses a bare forward `.Fwd` with no addend.)

## Regression lock
None.

## Likely fix
1. Tighten the local-path predicate in `thumb_adr_opcode` so a forward, not-yet-defined same-section label falls through to the `R_ARM_THM_ALU_PREL_11_0` relocation (2046) instead of using an undefined `st_value` at 2042. Cost: one condition — but only correct if that relocation path actually resolves same-section local forward labels, which is not shown and must be confirmed first.
2. Backpatch same-section forward `adr`/literal-`ldr` label references: when the label is undefined, queue a `(instruction-offset, symbol)` entry and patch the ADR immediate when the `name:` label is emitted, mirroring the existing branch/label machinery. Cost: medium (a pending-reference list plus a hook at label definition).

Not verified (no compiler change made).

**Fix complexity:** M

## Missing evidence
Needed but not obtained: (a) the body of `asm_sym_here` and the initialization of a forward local label's `Sym`/`ElfSym` before its `name:` line; (b) whether `R_ARM_THM_ALU_PREL_11_0` for a same-section local symbol is resolved by tcc's linker/fixup; (c) a disassembly of the emitted function showing the two `adr` immediates (which path the forward reference took). None of the listed framework tools supplies these: `irexec` reports `None` (the IR is unchanged and does not model the `adr`), `-dump-ir` / `-dump-ir-passes` show no pass effect, `TCC_DISABLE_PASS` already rules out every gated pass, `TCC_IR_VERIFY` checks IR well-formedness (not emitted immediates), and the `tests/unit/arm/armv8m` `ir_eval` interpreter runs straight-line IR without memory/globals and cannot model the emitted instruction or the asm-label machinery. Obtaining (a)–(b) requires reading the unshown sources (`asm_sym_here`, tccasm.c label/relocation code, ARM relocation fixup); (c) requires disassembling the tcc output (`objdump` / `tcc -S`), which is outside the framework toolset.

## Full program
```c
// target: thumb_adr_opcode - condition 3 - a forward same-section label is treated as already defined,
// so the first `adr` uses an undefined symbol value and does not match the later `adr` at the label.
#include <stdio.h>

__attribute__((noinline)) int adr_forward_diff(int seed)
{
    int a = 0, b = 0;
#if defined(__TINYC__) && (defined(__ARM__) || defined(__thumb__) || defined(__ARM_ARCH) || defined(__ARM_ARCH__))
    __asm volatile(
        "adr %0, .Fwd\n\t"
        "b .End\n\t"
        ".Fwd:\n\t"
        "adr %1, .Fwd\n\t"
        ".End:\n\t"
        : "=&r" (a), "=&r" (b)
        :
        : "memory");
#else
    a = seed;
    b = seed;
#endif
    return a == b;
}

int main(void)
{
    printf("%d\n", adr_forward_diff(7));
    return 0;
}
```
