# asm cbz/cbnz to a forward `label+N` drops the N

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `relocate`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`cbz r, 7f + 2` branches to `7:` instead of two bytes past it. No diagnostic.

## Reproducer
Program `out/cbz.c`. Judge: o0. The hosts run a C model of the asm (`#else`); by the asm, `7f + 2` is `adds #100`,
so `f(0)` is 100.

| build | output |
|---|---|
| hosts (C model) | `100` `111` |
| tcc -O0, -O1, -O2, -Os | `110` `111` (branched to `7:`) |

```c
#include <stdio.h>
__attribute__((noinline)) int f(int a)
{
  int r;
#ifdef __arm__
  __asm__ volatile("movs %0, #0\n\t"
                   "cbz %1, 7f + 2\n\t"
                   "adds %0, %0, #1\n"
                   "7:\n\t"
                   "adds %0, %0, #10\n\t"
                   "adds %0, %0, #100\n"
                   : "=&l"(r) : "l"(a) : "cc");
#else
  r = a ? 111 : 100;
#endif
  return r;
}
int main(void)
{
  printf("%d\n", f(0));
  printf("%d\n", f(1));
  return 0;
}
```

## Root cause
Pass: none (assembler and linker). `source/backend/arch/arm/thumb/arm-thumb-asm.c` emits `th_cbz(op.reg, 0, sign)` (line 4047) with
`greloca(..., R_ARM_THM_JUMP6, 0)` (line 3958), so `e.v` is stored nowhere. `arm-link.c:relocate`, R_ARM_THM_JUMP6
(lines 277-297, offset at 286), reads no addend and ORs `val - addr - 4` into the instruction.
Missing condition: the addend of the cbz target expression must reach the branch offset.

## Regression lock
none

## Likely fix
Encode `e.v` in the cbz immediate (or reject a non-zero addend). In relocate, decode `i:imm5` from `orig`, add it,
and clear those bits before ORing. Note the encoded value must follow one convention in both places.

**Fix complexity:** M

## Rejected fix attempt (batch q31, 2026-12-15)

- run `q31`: hidden tests 4/4, new suite failures 0, commits 1 (`~/bench-work/tinycc-agent/asm_cbz_forward_label/runs/q31/`)
- run `q31-refix`: hidden tests 4/4, new suite failures 0, commits 2 (`~/bench-work/tinycc-agent/asm_cbz_forward_label/runs/q31-refix/`)
- judge (Qwen4-35B-Q8) 2026-12-15 15:21:33: REJECTED: arm-link.c relocate() R_ARM_THM_JUMP6 decodes/clears the wrong bits: the CBZ/CBNZ i:imm5 field is bits 10:5 (mask 0x7e0), but the code reads bit 9 + bits 7:3 and clears 0x2f8 (bits 9,7,6,5,4,3), which skips bit 8, leaves bit 10 set, and clobbers Rn bits 4:3. For `cbz r, 7f + 2` the assembler stores addend 2 into the real i:imm5 (bit 5 set), relocate reads addend 0 and leaves bit 10 in the instruction, so the branch still goes to 7: and the register field can be corrupted; the same program from the report (and the new 1008 test's +4/cbnz variants) would still miscompile on real hardware/QEMU.
- judge (Qwen4-35B-Q8) 2026-12-15 16:08:12: REJECTED: tests/ir_tests/1008_asm_cbz_forward_label_addend.c: the #else C model of cbnz_forward_addend2 is inverted (`r = a ? 111 : 100;`). With the asm above it, a==0 leaves cbnz %1,7f+2 untaken so it falls through (+1 +10 +100 = 111) and a==1 takes it to 7f+2 (=100); the .expect (111,100) matches the ARM run but the host model prints 100,111, so the test's two references disagree and the cbnz twin is not locked by a gcc-derived expectation. Also commit 2 changes cbz_emit in source/backend/arch/arm/thumb/thop_branch.c, the codegen path, which is a different bug (compiler-generated cbz with a known 32..95-byte offset) from the reported inline-asm `label+N` addend drop; that belongs in its own report/commit, not in this fix.
- verdict: drop: rejected by the judge again after its refix: tests/ir_tests/1008_asm_cbz_forward_label_addend.c: the #else C model of cbnz_forward_addend2 is inverted (`r = a ? 111 : 100;`). With the asm above it, a==0 leaves cbnz %1,7f+2 untaken so it falls th

A new fix must answer the rejection above, not only pass the hidden tests.
