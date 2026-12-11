# `pack64_tautology` ignores writes to an address-taken `x` through its address: before the PACK64 and before a substituted use

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of `tcc_ir_opt_pack64_tautology`) · **Reported by:** GLM-5.4 (programs), Claude Opus 5.5 (judged, merged two reports)

## Summary

`tcc_ir_opt_pack64_tautology` (`source/opt/flat/fusion/pack64_tautology.c`) rewrites
`PACK64((unsigned)x, (unsigned)(x >> 32))` to `ASSIGN D = x`, and then replaces later uses of `D` by `x`. Both
steps check only for an instruction whose *dest vreg* is `x`. When `x`'s address is taken, a store through the
pointer (also a narrow one), a call, or inline asm can write `x` without naming it, in either window:

1. between the first read of `x` and the PACK64 (lines 223-233): the halves come from two values of `x`, the
   rewrite reads the new one;
2. between the PACK64 and a use of `D` the forward substitution rewrites (lines 248-277): the use reads the new `x`.

## Reproducer

`-O1`, `-O2`, `-Os` wrong; `-O0` and the hosts right. All judged `hit` against `tcc_ir_opt_pack64_tautology`
(2026-12-04); the IR interpreter names the pass (`ZZ2_p64t`).

Window 1:

```c
#include <stdio.h>
#include <stdint.h>
__attribute__((noinline)) uint64_t f(uint64_t x) {
  uint64_t *p = &x; unsigned lo = (unsigned)x; *p = 0xaaaaaaaa00000001ULL; unsigned hi = x >> 32;
  return ((uint64_t)hi << 32) | lo;
}
int main(void) { printf("%llu\n", (unsigned long long)f(0x1122334455667788ULL)); return 0; }
```

Hosts and tcc -O0 `12297829381042501512` (0xaaaaaaaa55667788); tcc -O1/-O2/-Os `12297829379609722881`
(0xaaaaaaaa00000001). The same with a call that writes `*p` instead of the store.

Window 2:

```c
#include <stdio.h>
#include <stdint.h>
__attribute__((noinline)) uint64_t f(uint64_t x) {
  uint64_t *p = &x; unsigned lo = (unsigned)x; unsigned hi = x >> 32;
  uint64_t r = ((uint64_t)hi << 32) | lo; *p = 0xaaaaaaaa00000001ULL; return r;
}
int main(void) { printf("%llu\n", (unsigned long long)f(0x1122334455667788ULL)); return 0; }
```

Hosts and tcc -O0 `1234605616436508552` (0x1122334455667788); tcc -O1/-O2/-Os `12297829379609722881`. With the
narrow store `*(unsigned *)p = 1` instead: `1234605615003729921`.

IR around the pass, window 2: before `0012: V3 <-- T7 PACK64 T4`, `0014: STORE`, `0015: T10 <-- V3 [LOAD]`;
after `0012: V3 <-- P0 [ASSIGN]`, `0015: T10 <-- P0 [LOAD]`. Window 1: `0005: T2***DEREF*** <-- #... [STORE]` ...
`0014: T10 <-- T8 PACK64 T5` becomes `0014: T10 <-- P0 [ASSIGN]`.

## Root cause

Both scans break only on a `has_dest` instruction whose dest vreg is `D` or `x` (plus labels and control flow in
the second). A STORE / STORE_INDEXED has the pointer as dest; a call or inline asm writes memory without a dest.

## Regression lock

`tests/ir_tests/bug_pack64_tautology_redef.c` covers a direct reassignment of `x` only.

**Missing condition:** when `x` is address-taken, no store, call or inline asm lies between the first read of `x`
and the PACK64, nor between the PACK64 and a substituted use.

## Likely fix

Skip the rewrite when `x` is a PARAM/VAR whose address is taken (the TEMP case is what the pass is for; copy_prop
handles the rest), or stop both scans at the first STORE / STORE_INDEXED / store-postinc / FUNCCALL* / INLINE_ASM
when it is.

**Fix complexity:** S
