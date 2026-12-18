# `tcc_icf_try_fold` masks all bytes of call/branch relocations, folding branches with different opcodes or condition codes

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (function review of `tcc_icf_try_fold`, judge "hit") · **Reported by:** Antigravity, 2026-12-16

## Summary

`tcc_icf_try_fold` calls `icf_hash_body` and `icf_same_body` (`source/backend/generators/icf.c`) to check whether two static function bodies are identical. For every relocation where `icf_reloc_skips_bytes` (`icf.c:224-227`) returns non-zero (`icf_reloc_is_call`, which includes `R_ARM_THM_JUMP19` and `R_ARM_THM_PC22`), both functions skip comparing all `icf_reloc_width(type)` (4) bytes at `r_offset`. On Thumb-2, `R_ARM_THM_JUMP19` (`beq.w` vs `bne.w`) and `R_ARM_THM_PC22` (`b.w` vs `bl`) encode the condition code and branch/link opcode bits inside those 4 bytes, so two functions differing only in branch condition (`beq target_fn` vs `bne target_fn`) or link bit fold together.

## Reproducer

File: `out/icf_2.c` (`// expect: 7 1`):

```c
// expect: 7 1
#include <stdio.h>

int target_fn(void);

__attribute__((naked, noinline)) static int s1(int x) {
    (void)x;
    asm volatile(
        "cmp r0, #0\n\t"
        "beq target_fn\n\t"
        "mov r0, #1\n\t"
        "bx lr\n\t"
    );
}

__attribute__((naked, noinline)) static int s2(int x) {
    (void)x;
    asm volatile(
        "cmp r0, #0\n\t"
        "bne target_fn\n\t"
        "mov r0, #1\n\t"
        "bx lr\n\t"
    );
}

__attribute__((noinline)) int target_fn(void) {
    return 7;
}

int main(void) {
    int a = s1(0);
    int b = s2(0);
    printf("%d %d\n", a, b);
    return 0;
}
```

Output:
- `-O0`: `7 1`
- `-O1`, `-O2`, `-Os`: `7 7`
- `-O1` with `TCC_DISABLE_PASS=icf`: `7 1`

Disassembly (`armv8m-tcc -fno-pic -mno-sb-relative-got -O1 -c`) shows `s1` has `f43f affe` (`beq.w`, `R_ARM_THM_JUMP19 target_fn`) and `s2` had `f47f affe` (`bne.w`, `R_ARM_THM_JUMP19 target_fn`), yet `main` calls `s1` for both `s1` and `s2`.

## Root cause

`source/backend/generators/icf.c`: `tcc_icf_try_fold` (lines 430, 438) delegates equality to `icf_hash_body` (line 250) and `icf_same_body` (line 317), which skip all 4 bytes whenever `icf_reloc_skips_bytes(type)` is true (`icf.c:224-227`), treating `R_ARM_THM_JUMP19` (conditional branch), `R_ARM_THM_PC22`, etc. as having no non-displacement encoding bits.

Missing condition: `icf_hash_body` and `icf_same_body` must compare the non-displacement opcode and condition bits of a branch/call relocation (or `icf_reloc_skips_bytes` must mask only the displacement bits, not conditional/opcode bits).

## Regression lock

none

## Likely fix

Either exclude `R_ARM_THM_JUMP19` (and any relocation whose encoding carries non-displacement opcode/condition bits unless masked per-reloc) from `icf_reloc_skips_bytes`, or mask only the immediate displacement bits per ARM relocation type in `icf_hash_body` and `icf_same_body` (for `R_ARM_THM_PC22` comparing the `BL` vs `B.W` bit `[12]` of the second halfword, and for `R_ARM_THM_JUMP19` comparing condition bits `[9:6]` of the first halfword).

**Fix complexity:** S
