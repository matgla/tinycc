# mem_inline expands a narrow memcpy/memset into a register-promoted local as a whole-register store

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of `mi_try_expand`) · **Reported by:** claude-sonnet-5-5

## Summary

`mi_try_expand` resolves a `memcpy`/`memset` destination `T <- &V` (V a VAR vreg, `mi_resolve_lea_base` returns 1) and then
emits one `STORE V <- piece` of the piece width (1 or 2 bytes). A STORE to a VAR vreg writes the whole register, so the other
bytes of the local are lost: `memcpy(&x, &c, 1)` into an `unsigned x` leaves `x == c`, not `(x & ~0xff) | c`. Wrong at -O1, -O2, -Os.

## Reproducer

```c
#include <stdio.h>
#include <string.h>
__attribute__((noinline)) unsigned f2(unsigned v, unsigned char s){ unsigned x=v; memcpy(&x,&s,1); return x; }
__attribute__((noinline)) unsigned f6(unsigned v){ unsigned x=v; memset(&x,0,1); return x; }
int main(void){ printf("%x\n", f2(0x11223344,0xcc)); printf("%x\n", f6(0x11223344)); return 0; }
```

Files: `out/b1.c` (also `out/b2.c` 2-byte memcpy, `out/c2.c` short/int variants h4, h6).
-O0 and the hosts: `112233cc`, `11223300`. tcc -O1/-O2/-Os: `cc`, `0`. `2-byte`: want `1122aabb`, got `aabb`.

IR after `mem_inline` (f2): `T0 <-- &V0; T3 <-- P1 [LOAD]; V0 <-- T3 [STORE]; T2 <-- V0 [LOAD]` : the byte store replaced V0 whole.

## Root cause

source/opt/flat/memory/mem_inline.c: `mi_try_expand`, the `dst_var` path: set at lines 447-448, used at 578-585 (memcpy) and
604-611 (memset), after `mi_resolve_lea_base` line 161-167 returns the VAR operand. Nothing compares the piece width (`ws[k]`,
at most the whole object only when nn equals the variable's size) with the width of the variable V.

Missing condition: a VAR-vreg destination (r == 1) may be used only when the single piece covers the whole variable (nn == size of V).

## Regression lock

none

## Likely fix

In the `r == 1` branch for dst, require `nn` equal to the byte size of the VAR's type (else decline, `return 0`); the same
check for src is harmless (loads of the low bytes read correctly) but also wrong for nn larger than the variable.
Alternatively emit read-modify-write (AND/ORR or BFI) into the VAR for narrower pieces.

**Fix complexity:** S
