# mem_inline reads a narrow memcpy source from a wider register-promoted local as the whole register

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `mi_resolve_lea_base`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`memcpy(&c, &y, 1)` (or 2) whose source `y` is a register-promoted `int` local (`T <- &V`, `mi_resolve_lea_base`
returns 1) is expanded to `T3 <-- V_y [LOAD]` retyped to the piece width, then `V_c <-- T3 [STORE]`. A LOAD of a
VAR vreg reads the whole register: nothing truncates it to the piece's 1 or 2 bytes, so the destination receives all
32 bits of `y`. Wrong at -O1, -O2 and -Os; -O0 is right. The destination here is exactly as wide as the copy, so
this is not the destination-side defect of `mem-inline-narrow-store-into-register-local.md` (whose fix, checking the
destination's width, leaves this case wrong; that report calls the source side harmless).

## Reproducer
Reduced from `out/a2.c` (judge: hit; its functions `f`, `g` and the `s` copy in `h2`):
```c
#include <stdio.h>
#include <string.h>
__attribute__((noinline)) int f(int x) {
  unsigned char c = 0;
  int y = x + 1;
  memcpy(&c, &y, 1);
  return c;
}
__attribute__((noinline)) int g(int x) {
  unsigned short h = 0;
  int y = x + 1;
  memcpy(&h, &y, 2);
  return h;
}
int main(void) {
  printf("%d %d\n", f(0x12345677), g(0x12345677));
  return 0;
}
```

| | output |
|---|---|
| gcc -O2 (host) | `120 22136` |
| tcc -O0 | `120 22136` |
| tcc -O1 / -O2 / -Os | `305419896 305419896` |
| tcc -O1, `TCC_DISABLE_PASS=mem_inline` | `120 22136` |

IR after `mem_inline` (f): `T1 <-- &V1; T3 <-- V1 [LOAD]; V0 <-- T3 [STORE]; T2 <-- V0 [LOAD]; RETURNVALUE T2`.
-O1 code of `f`: `adds r1, r0, #1; mov r0, r1; bx lr` (no `uxtb`).

## Root cause
Pass: `mem_inline` (shown by the disabling run).
`source/opt/flat/memory/mem_inline.c`: `mi_try_expand` sets `src_var` at lines 450-459 from `mi_resolve_lea_base`
(lines 161-167 return the VAR operand), and the memcpy expansion (lines 558-564) emits
`LOAD d <- irop_retype_scalar(src_varop, mi_btype(ws[k]))`. Retyping the VAR operand to a byte/halfword does not make
the read narrow: a LOAD from a VAR vreg is a copy of the whole register.
Missing condition: a VAR-vreg source (r == 1) may be used only when the piece covers the whole variable (nn == size
of V), or the loaded value must be zero-extended to the piece width.

## Regression lock
none

## Likely fix
In the `r == 1` branch for the source, require `nn` equal to the byte size of the VAR's type (else keep the call),
the same check the destination needs (`mem-inline-narrow-store-into-register-local.md`); or emit a UBFX/AND of the
piece width after the load.

**Fix complexity:** S
