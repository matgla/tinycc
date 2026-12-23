# x86_64 inline asm writes outputs back in operand order, clobbering a later output's home register

**Status:** closed (fixed 2026-12-24: `x86_64` `asm_gen_code` now sequences output write-backs as a parallel move with non-reg stores first, last-writer-wins for shared home registers, self-move removal, and push/pop cycle breaking; verified `r1_3.c` prints `100` at `-O0` and `-O2`) · **Severity:** correctness (miscompile) · **Found:** 2026-12-09 (local review of `asm_compute_constraints`, verified 2026-12-15) · **Reported by:** qwen4-35b-a3b (reproducer `r1_3.c`) + Antigravity (disassembly, IR, root cause)

## Summary

`r1_3.c` has two inline-asm outputs in `f_early_base`: `"=&b"(outp)` (dead after the asm) and `"=r"(loaded)` (returned by `f_early_base`). Register allocation assigns `R0` (`rax`) as the home register for both `outp` and `loaded`, and `loaded` is also allocated `eax` as its asm register (`movl %3, %1`). After the asm body writes `arr[0]` (`100`) into `eax`, `asm_gen_code`'s epilog writes outputs back in operand order (`0..nb_outputs-1`) and emits `mov rax, rbx` for output 0 (`outp`), overwriting `loaded` in `rax` with `outp` (`arr + 2`) before returning. Hosts (`gcc`, `clang`) print `100`; `x86_64-tcc` prints garbage stack-pointer bits at `-O0`, `-O1`, `-O2`, and `-Os`.

The ARM Thumb `asm_gen_code` had the same operand-order write-back bug and was fixed in commit `fce95a8380` ("thumb inline asm: sequence the output stores as a parallel move"); `x86_64-asm.c`'s `asm_gen_code` still writes outputs back sequentially.

## Reproducer

Program (`~/.cache/tinycc-review/fsec/next35-l2/x86_64_asm__asm_compute_constraints/out/r1_3.c`):

```c
#include <stdio.h>

__attribute__((noinline))
int f_early_base(int *arr)
{
    register int *p asm("rbx");
    int *outp;
    int loaded;

    p = arr;

    __asm__ volatile ("movq %2, %0\n\t"
                      "movl %3, %1"
                      : "=&b"(outp), "=r"(loaded)
                      : "r"(arr + 2), "m"(*p)
                      : "memory");

    return loaded;
}

int main(void)
{
    int arr[4] = {100, 200, 300, 400};
    printf("%d\n", f_early_base(arr));
    return 0;
}
```

Commands & outputs:

- `gcc -O2 r1_3.c -o r1_3_gcc && ./r1_3_gcc` -> `100`
- `clang -O2 r1_3.c -o r1_3_clang && ./r1_3_clang` -> `100`
- `./libs/tinycc/x86_64-tcc -Blibs/tinycc -ccompat -O0 -c r1_3.c -o r1_3.o && gcc r1_3.o -o r1_3 && ./r1_3` -> `514451304` (stack pointer low 32 bits; varies across runs: `-O1` `-34235704`, `-O2` `318142904`, `-Os` `-1843934248`)

IR after allocation (`./libs/tinycc/x86_64-tcc -Blibs/tinycc -ccompat -O0 -dump-ir -c r1_3.c`):

```text
0000: R1(T3) <-- R0(P0) [LOAD]
0001: R0(T0) <-- R0(P0) ADD #8
0002: R1(T1) <-- R1(T3) [ASSIGN]
0003: VReg? <-- R0(T0)
0004: VReg? <-- R1(T1)***DEREF***
0005: VReg? <-- #0
0006: R0(V0) <--
0007: R0(V1) <--
0008: R0(T2) <-- R0(V1) [LOAD]
0009: RETURNVALUE R0(T2)
```

Disassembly of `f_early_base` (`objdump -d -M intel r1_3.o`):

```asm
   b: 48 89 f8             mov    rax,rdi
   e: 48 89 c1             mov    rcx,rax
  11: 48 83 c0 08          add    rax,0x8
  15: 53                   push   rbx
  16: 48 89 c3             mov    rbx,rax        ; outp = arr + 2 in rbx
  19: 8b 01                mov    eax,DWORD PTR [rcx] ; loaded = *p = 100 in eax
  1b: 48 89 d8             mov    rax,rbx        ; output 0 write-back overwrites eax!
  1e: 5b                   pop    rbx
  1f: 48 63 c0             movsxd rax,eax
  22: c9                   leave
  23: c3                   ret
```

## Root cause

Pass: none (wrong already at `-O0`, backend inline-asm codegen).

`source/backend/arch/x86_64/x86_64-asm.c`, `asm_gen_code` lines 1895–1936: the epilog loops `for (i = 0; i < nb_outputs; i++)` and immediately emits `tcc_gen_mach_store_from_reg(op->reg, &mop)` (or writes to the callee-saved stack slot) for each output in operand order. Because `outp` (`V0`, dead after the asm) and `loaded` (`V1`, live after the asm) both have register home `R0` (`rax`), and `loaded` was allocated `op->reg = RAX`, storing output 0 (`outp`, `rbx` -> `rax`) overwrites `loaded`'s value in `rax` before output 1's (no-op `rax` -> `rax`) turn.

Missing condition: output write-backs in `x86_64` `asm_gen_code` must be sequenced as a parallel move (just as `arm-thumb-asm.c` does since commit `fce95a8380`), so no write-back overwrites a register that is still another output's `op->reg` source (or a register needed as an address/temp), and cycles are broken via a stack push/pop. (Dead outputs whose home aliases a live output's register or home could also be skipped or written safely only if they don't clobber live outputs, though parallel-move sequencing handles arbitrary output permutations too.)

## Regression lock

None.

## Likely fix

Port the parallel-move output write-back sequencer from `source/backend/arch/arm/thumb/arm-thumb-asm.c` (`fce95a8380`) to `x86_64-asm.c` (`asm_gen_code`, lines 1895–1936): emit non-register-home stores first, emit register-home stores only when the destination register is no longer read as a source by any remaining output store, and break cycles using stack `asm_push`/`asm_pop`.

**Fix complexity:** S
