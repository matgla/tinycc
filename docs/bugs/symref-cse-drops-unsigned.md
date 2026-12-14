# ssa:cprop symref CSE rewrites `*&sym` to `*Tn` and loses the operand's unsigned flag, so an unsigned char/short load sign-extends

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-05 (review of `source/opt/ssa/scalar/cprop.c`) · **Reported by:** GLM-5.4

## Summary
`ssa_opt_symref_operand_cse_rewrite_one` (cprop.c:804) replaces a deref operand
`GlobalSym***DEREF***` by the TEMP of an earlier `Tn = &sym`. It keeps only
`btype` and `is_lval`; the whole operand is zeroed first, so `is_unsigned`
(and `is_complex`, and for STRUCT the `u.s.ctype_idx`) is cleared. A LOAD of an
`unsigned char` through that operand is then emitted as a signed (extending)
byte load.

## Reproducer
`out/symref_unsigned.c`:

```c
#include <stdio.h>
unsigned char g = 200;
signed char h = -3;
volatile int mode;
int main(void);
__attribute__((noinline)) int f(void) {
  unsigned char *p = &g;
  signed char *q = &h;
  int r = (int)g;
  int r2 = h;
  if (mode) { p = q; }
  return r + r2 + (p != q);
}
int main(void) {
  printf("%d\n", f());
  return 0;
}
```

Output: hosts (clang ASan/UBSan, clang -O2, gcc -O2) and tcc -O0: `198`.
tcc -O1, -O2, -Os: `-58` (200 read as -56).

IR, pass `ssa:cprop`, function `f`:

```
before:  0000: T4 <-- GlobalSym(1597) [ASSIGN]          ; T4 = &g
         0002: T6 <-- GlobalSym(1597)***DEREF*** [LOAD]  ; unsigned char
         0003: T7 <-- GlobalSym(1598)***DEREF*** [LOAD]
after:   0002: T6 <-- T4***DEREF*** [LOAD]               ; is_unsigned now 0
         0003: T7 <-- T5***DEREF*** [LOAD]
```

## Root cause
`source/opt/ssa/scalar/cprop.c: ssa_opt_symref_operand_cse_rewrite_one`, lines
840-845: `*opnd_io = (IROperand){0};` then only tag, is_lval and btype are
restored. Unlike `ssa_cprop_imm_for_use` (which copies `is_unsigned` from the
use site) this rewrite drops it.

Missing condition: the rewritten operand must carry every flag codegen reads
for the access width/extension, i.e. `is_unsigned` (and `is_complex`, STRUCT
`ctype_idx`) must be copied from the old operand, or the rewrite must be
refused when one of them is set.

## Regression lock
none yet.

## Likely fix
Save `is_unsigned` (and `is_complex`; for `btype == IROP_BTYPE_STRUCT` bail
out, since `u.s.ctype_idx` cannot be kept in a VREG operand) next to
`saved_btype` and restore them after the zeroing.

**Fix complexity:** S
