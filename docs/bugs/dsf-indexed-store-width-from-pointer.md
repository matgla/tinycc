# diamond_store_fwd takes the access width of a STORE_INDEXED from the base pointer's type

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-11 (Sonnet review of `dsf_decompose_store_addr`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
In `dsf_decompose_store_addr` `out->btype = irop_get_btype(dest)` is read before the op is known.
For `TCCIR_OP_STORE` the dest is an lval and its btype is the stored width. For `TCCIR_OP_STORE_INDEXED`
the dest is the non-lval base pointer, so btype is the pointer type (INT32) whatever the store width.
A byte `STORE_INDEXED` therefore compares equal to a word store and `dsf_load_matches_addr` accepts a
4-byte load, which `ssa:diamond_store_fwd` replaces by the constant: the three upper bytes the load
reads are lost.

## Reproducer
out/dsf_byte_store_as_word.c:
```c
#include <stdio.h>
#include <string.h>
__attribute__((noinline)) unsigned i4(unsigned *p, int k, int c) {
  unsigned char *b = (unsigned char*)p;
  if (c > 3) { p[k] = 5; } else { b[k*4] = 5; }
  return p[k];
}
int main(void) {
  unsigned a[8];
  for (int c = 0; c < 8; c += 5) {
    memset(a, 0xAB, sizeof a);
    printf("%x\n", i4(a, 3, c));
  }
  return 0;
}
```
| build | output |
|---|---|
| hosts, tcc -O0 | `ababab05` `5` |
| tcc -O1 / -O2 / -Os | `5` `5` |

Judge verdict: hit, irexec `ssa:diamond_store_fwd`. (The else arm is a byte store, the load reads 4 bytes.)
With `TCC_DISABLE_PASS=ssa:diamond_store_fwd` -O1 and -O2 print `ababab05` `5` (QEMU, `tcc_run`). The -O1 code of `i4`
is `str.w r2,[r0,r1,lsl #2]` / `strb.w r2,[r0,r1,lsl #2]` in the arms, then `movs r0,#5`: the load is gone. Also
`out/c1.c` (function `i4`, 4th line of output).

## Root cause
source/opt/ssa/memory/diamond_store_fwd.c: `dsf_decompose_store_addr` line 184
(`out->btype = irop_get_btype(dest)`), used by line 450 (`then_addr.btype != else_addr.btype`)
and by `dsf_load_matches_addr` (`dsf_btype_size(addr->btype)`).
Missing condition: the stored width of a STORE_INDEXED is the width of its src1 value / the store's
element type, not the btype of the base pointer operand.

Related, same mistake in another pass: `sccp-indexed-store-width-taken-from-base-register.md` (ssa:sccp,
`sccp_store_target_off`). A separate fix site.

## Regression lock
none.

## Likely fix
In the STORE_INDEXED branch take the width from the stored value operand (src1 btype) or from the
instruction's access type, and bail (return 0) when it is unknown.

**Fix complexity:** S
