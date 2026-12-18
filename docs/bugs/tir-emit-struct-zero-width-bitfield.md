# `tir_emit_struct` writes a zero-width bitfield (`int : 0;`) as a full named member `int __tir_m1;`

**Status:** open · **Severity:** correctness (debug tool: the saved IR file does not compile) · **Found:** 2026-12-16 (group review of `source/ir/tir.c`) · **Reported by:** Antigravity, 2026-12-16

## Summary
When emitting a struct containing a zero-width bitfield (`int : 0;`), `tir_emit_struct` reads `bits = BIT_SIZE(mt.t)` (`0`) and then checks `if (bits)` to decide whether to emit `: bits`. Because `bits == 0`, it emits a regular member `int __tir_m1;` instead of `int : 0;`, inflating the struct size and failing the `_Static_assert`.

## Reproducer
`out/b_zero_bf.c` (`// judge: tir`):
```c
// judge: tir
#include <stdio.h>

struct ZeroBf {
  int a : 3;
  int : 0;
  int b : 3;
};

__attribute__((noinline)) int f(struct ZeroBf s)
{
  return s.a + s.b + (int)sizeof(struct ZeroBf);
}

int main(void)
{
  struct ZeroBf s = { 1, 2 };
  printf("%d\n", f(s));
  return 0;
}
```
Saved `f.c`:
```c
struct ZeroBf
{
  int a : 3;
  int __tir_m1;
  int b : 3;
};
_Static_assert(sizeof(struct ZeroBf) == 8, "tir: struct ZeroBf has another layout");
```
- `-O0`, `-O1`, `-O2`, `-Os`: `judge` verdict `hit` (`rejected`: `f.c:9: error: tir: struct ZeroBf has another layout`).

## Root cause
Pass: none (the IR writer). `source/ir/tir.c`: `tir_emit_struct` (lines 628-641) tracks bitfield status using `int bits = 0;` and tests `if (bits)` at line 638, conflating non-bitfields with zero-width bitfields (`mt.t & VT_BITFIELD` with `BIT_SIZE(mt.t) == 0`).
Missing condition: a member with `VT_BITFIELD` and `BIT_SIZE(mt.t) == 0` must be emitted as an unnamed `: 0` bitfield, not a non-bitfield member.

## Regression lock
none

## Likely fix
Track `const int is_bf = !!(mt.t & VT_BITFIELD);`, pass `NULL` (or empty name) to `tir_decl_str` when `is_bf && bits == 0`, and check `if (is_bf)` at line 638 to emit `  %s : %d;\n`.

**Fix complexity:** S
