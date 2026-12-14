# Constant `op` constant with a `_Complex long long` result (`4LL*1i`, `4LL*(3+1i)`) is lowered as one 64-bit scalar op on slot addresses

**Status:** open · **Severity:** correctness (miscompile, wild read / fault) · **Found:** 2026-12-11 (Sonnet review of `gen_complex_float_cmp`; NOT that function) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification, cause)

## Summary
`4LL * 1i` (GNU `1i` is `_Complex int`, so the result is `_Complex long long`) gives garbage parts; `4LL * (3 + 1i)`
faults. Both operands are constants, so gen_op_impl skips the component-wise integer complex code ("gen_opic
constant-folds those"), but a `_Complex long long` does not fit a CValue: the usual conversions materialise both
constants in a temporary slot, and the generic 64-bit path then multiplies the slot contents as one `long long` and
uses the product as the address of the 16-byte result.

## Reproducer
Reduced from `out/g1.c` (claude-opus-5-5):
```c
#include <stdio.h>
int main(void){
  long long _Complex A = 4LL*1i;
  long long _Complex L = 7+(5LL<<35)*1i;
  printf("%lld %lld\n", __real__ A, __imag__ A);
  printf("%lld %lld\n", __real__ L, __imag__ L);
  return 0; }
```

| | output |
|---|---|
| gcc, clang (-m32) | `0 4` / `7 171798691840` |
| tcc -O0 | `1152924156751253440 1152924670266180597` / `7 1152924670266180597` |
| tcc -O1, -O2 | `1152923297757794240 1152923811272721197` / `0 1` |

(`tcc_run`; the garbage is memory read at an address built from the slot contents.) `long long _Complex H = 4LL *
(3 + 1i);` (hosts `12 4`) is a HardFault at -O0 (CFSR=0x01000000); `4LL + 1i` is garbage too. The non-constant
`k * 1i` with `long long k` is right (it takes gen_complex_int_arith). Pack programs: `out/g1.c` (judge `o0`),
`out/g2.c`, `out/c2.c`, `out/f1.c` (judge `hit` at -O1 and up: their `L = 7+(5LL<<35)*1i` is garbage at every level,
and -O0 happens to print the hosts' result), `out/b3.c`, `out/b4.c`, `out/a3.c` e7, `out/a2.c` t10/t11 (`o0`).

IR before optimizations of `A = 4LL*1i` (global A), -O0:
```
0000: StackLoc[-16] <-- #4 [STORE]
0001: StackLoc[-8] <-- #0 [STORE]
0002: StackLoc[-16] <-- #0 [STORE]
0003: StackLoc[-8] <-- #1 [STORE]
0004: T0 <-- StackLoc[-16] [ASSIGN]
...
0012: T9 <-- T1 UMULL T5
...
0021: T17 <-- T18 OR T10
0023: PARAM1[call_0] T17          (memmove(&A, T17, 16))
```
`4LL + 1i` gives `T0 <-- StackLoc[-16] ADD StackLoc[-16]` passed as the memmove source.

## Root cause
Pass: none (front end).
source/frontend/gen/op/op.c:1149-1162 (gen_op_impl): integer complex `+ - * /` goes to gen_complex_int_arith only
`if (!(l_c && r_c))`; with two constants it falls through to the generic path. The usual arithmetic conversion to
`_Complex long long` materialises each constant in a 16-byte temp slot (cast.c, the constant `_Complex long long`
branch; both land in the same slot, which is complex-llong-const-cast-temp-slot-not-held.md), and the operation is
then done as a single `long long` op whose result is taken as the address of the complex value.
Missing condition: the "both constant" shortcut applies only when the result type can be folded in a CValue
(not a 16-byte `_Complex long long`); otherwise the component-wise code must run.

## Regression lock
none

## Likely fix
In gen_op_impl, take the gen_complex_int_arith path also for two constants when the common complex type is
`_Complex long long` (or fold the two parts by hand into a materialised constant). Fixing the shared temp slot alone
does not remove the scalar operation.

**Fix complexity:** M
