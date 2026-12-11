# ssa:cprop forwards the read of a `signed char`/`short` slot as a register use of the variable: the extending load is lost

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of `ssa_gen_cprop_copy_var_stackoff`) · **Reported by:** claude-sonnet-5-5

## Summary

`ssa_gen_cprop_copy_var_stackoff` (source/opt/ssa/scalar/cprop.c) turns `T <-- V [ASSIGN]`, a read of the address-taken
local V's stack slot, into uses of the vreg `V` and deletes the copy. When V is a `signed char` or `short` the ASSIGN is an
extending load of the slot (`ldrsb`/`ldrsh`); a use of the vreg `V` is a whole-word read of V's home (`ldr`). The two agree only
while the upper bytes of the slot hold the sign extension. A byte or halfword store through `&V` (the callee writes `*p`) changes
only the low bytes, so the word read gives another value than the extended load.

The checks on the btype only demand that source and dest are equal (INT8 with INT8, signed with signed). The sibling
`ssa_gen_cprop_copy_param` has the missing guard ("A sub-word PARAM/VAR LOAD is where AAPCS-promoted upper bits get masked") and
bails for INT8/INT16; the stackoff variant has none. Wrong at -O1, -O2 and -Os; -O0 and the hosts agree.

## Reproducer

Program: ~/.cache/tinycc-review/son55/cprop__ssa_gen_cprop_copy_var_stackoff/out/n4.c (judge: `hit`; same shape with `short`: n2.c,
with a zero-initialised slot and a `switch` on -56: m2.c).

```c
#include <stdio.h>
int flag;
__attribute__((noinline)) void put8(signed char *p, int k) { if (flag) *p = (signed char)k; }
__attribute__((noinline)) int f(int k) {
  signed char c = -1;
  put8(&c, k);
  switch (c) {
  case 1: return 11;
  default: return 22;
  }
}
int main(void) { flag = 1; printf("%d %d %d\n", f(1), f(-7), f(2)); return 0; }
```

Output (hosts: clang with ASan/UBSan, clang -O2, gcc -O2; tcc -O0):  `11 22 22`
tcc -O1: `22 22 22`, tcc -O2: `22 22 22`, tcc -Os: `22 22 22`.

The slot of `c` holds 0xFFFFFFFF; `put8` stores the byte 0x01, so the slot is 0xFFFFFF01. `ldrsb` gives 1, `ldr` gives -255.

IR before and after `ssa:cprop` (function f):

```
before:  V0 <-- #-1 [ASSIGN]         after:  V0 <-- #-1 [ASSIGN]
         T0 <-- &V0                          T0 <-- &V0
         PARAM0 T0 / PARAM1 P0               PARAM0 T0 / PARAM1 P0
         CALL put8                           CALL put8
         T1 <-- V0 [ASSIGN]                  NOP
         CMP T1,#1                           CMP V0,#1
```

Code: -O0 `ldrsb.w r0, [sp, #4]; cmp r0, #1`; -O1/-O2/-Os `ldr r1, [sp, #4]; cmp r1, #1`.

With `TCC_DISABLE_PASS=ssa_phi_opt,ssa:guard_collapse` the judge still says hit with culprit `ssa:cprop`; with `ssa:cprop` added to
the list the program agrees. (`ssa_phi_opt` and `ssa:guard_collapse` forward the same ASSIGN into the CMP in the same way and
miss it too when `ssa:cprop` is off: they need the same guard.)

## Root cause

source/opt/ssa/scalar/cprop.c: `ssa_gen_cprop_copy_var_stackoff`, the btype block at lines 627-637 (the replacement at 712).
`src` is an INT8/INT16 slot read, so `T` is the sign/zero-extended byte or halfword; `ssa_opt_replace_all_uses(dest_vr, src_vr)`
makes each use read the vreg V, which the backend loads from the home as a word.

Missing condition: the copy may be forwarded only when the slot read does not extend, i.e. src is not INT8/INT16 (or V is not address-taken and its register always holds the extended value).

## Regression lock

none

## Likely fix

After the btype/unsigned check add the guard of `ssa_gen_cprop_copy_param`:
`if (sb == IROP_BTYPE_INT8 || sb == IROP_BTYPE_INT16) return 0;`.

**Fix complexity:** S
