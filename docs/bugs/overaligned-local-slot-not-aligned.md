# A local declared `_Alignas(16)` / `aligned(16)` is not 16-byte aligned: the frame gives it 4-byte alignment

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-09 (verification of the Sonnet review of `btype_alignas`) · **Reported by:** claude-opus-5-5 (program and verification)

## Summary
C11 6.2.8 / 6.7.5: an object declared `_Alignas(16)` must be 16-byte aligned. tcc parses the alignment
(btype_alignas returns it, decl_initializer_alloc raises `align` to it) but the local's frame slot is not 16-byte
aligned at any level: `(uintptr_t)&x & 15` is 4. `int x __attribute__((aligned(16)))` behaves the same.
Mentioned, not reduced, in alignof-of-local-ignores-declared-alignment.md and nrvo-overaligned-local-loses-alignment.md
(both are about other code: `__alignof__` of a local, and sret_nrvo); no report covers the slot itself.

## Reproducer
`out/al16.c` (found by `out/q1.c`, judge `o0`):
```c
#include <stdio.h>
#include <stdint.h>
__attribute__((noinline)) unsigned al(const void *p) { return (unsigned)((uintptr_t)p & 15u); }
__attribute__((noinline)) int t(int k)
{
  _Alignas(16) int x = k;
  return (int)al(&x) + x;
}
int main(void) { printf("%d\n", t(2)); return 0; }
```

| | output |
|---|---|
| gcc -O2, clang -O2, clang ASan/UBSan | `2` |
| tcc -O0, -O1, -O2, -Os | `6` |

Run on QEMU (mps2-an505, `tcc_run`). The judge: `o0       al16.c host (0, '2\n'), tcc -O0 (0, '6\n')`.

-O0 code of `t` (armv8m-tcc -O0 -fno-pic -mno-sb-relative-got):
```
push {lr}; sub sp, #12; mov r1, r0; str r1, [sp, #4]; add r0, sp, #4; bl al; ...
```
No realignment of sp (no `bic`/frame pointer alignment), and the slot is at sp+4 in a 16-byte frame whose entry sp is
only 8-byte aligned (AAPCS), so no placement within this frame could be 16-aligned.

## Root cause
Pass: none (frame layout / prologue).
- source/frontend/gen/init/alloc.c:769-774 raises `align` to the declared alignment for the slot offset; nothing
  makes the frame itself honour an alignment above the AAPCS 8 bytes (inference from the disassembly above: the
  slot ends at sp+4 and no prologue realigns sp; the exact place where the slot's offset loses its alignment was not
  traced).
Missing condition: a function with a local whose declared alignment exceeds 8 must realign its frame (sp aligned down
in the prologue, the old sp restored in the epilogue, or a dedicated base register) and place the slot at that
alignment.

## Regression lock
none

## Likely fix
Record the largest local alignment of the function; when it is above 8, emit `mov rX, sp; bic sp, sp, #(A-1)` style
realignment in the prologue (restoring from rX / the frame pointer in the epilogue), and keep the slot offset a
multiple of A from the realigned base. Alternatively reject such declarations with an error rather than ignore them.

**Fix complexity:** L
