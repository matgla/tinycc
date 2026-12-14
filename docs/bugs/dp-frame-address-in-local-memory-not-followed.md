# -Wreturn-local-addr: a local's address stored in a struct member or array element and returned from there (`s.p = &x; return s.p;`) is not reported

**Status:** open · **Severity:** correctness (missing diagnostic) · **Found:** 2026-12-11 (Sonnet review of `lt_dangling_check`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The -Wreturn-local-addr dataflow of `lt_dangling_check` follows a frame address through variables, temps and globals
only. Stored into a local aggregate's memory (`s.p = &x`, `a[0] = &x`) and loaded back, it is lost:
`struct S s; s.p = &x; return s.p;` returns x's address with no warning at any level. gcc -O2 reports it.

## Reproducer
```c
// diag: -Wreturn-local-addr -Wdangling-pointer
#include <stdio.h>
struct S { int *p; };
__attribute__((noinline)) int *f4(int k) {
  int x = k;
  struct S s;
  s.p = &x;
  return s.p; // expect-warning: may return the address
}
int main(void) { printf("%d\n", f4(1) != 0); return 0; }
```

`armv8m-tcc -ccompat -mcpu=cortex-m33 -mthumb -mfloat-abi=soft -Wdangling-pointer -Wreturn-local-addr -c`:

| program (pack `out/`) | line | gcc -m32 -O2 | tcc -O0, -O1, -O2, -Os |
|---|---|---|---|
| a3.c f4 `s.p = &x; return s.p;` | 8 | `function returns address of local variable` | nothing |
| a3.c f5 `a[0] = &x; a[1] = &y; return a[k & 1];` | 14 | nothing | nothing |

Judge verdict `o0` (a3.c). f5 is shown for completeness only: gcc does not warn there either (its stated
expectation was Sonnet's), so only f4 proves the missing diagnostic.

## Root cause
Pass: none (diagnostic, -Wreturn-local-addr).
Raw IR of f4 at -O0:
```
0000: V0 <-- P0 [LOAD]
0001: T1 <-- Addr[StackLoc[-4]]
0002: T2 <-- &V0
0003: T1***DEREF*** <-- T2 [STORE]
0004: T3 <-- Addr[StackLoc[-4]]
0005: T4 <-- T3***DEREF*** [LOAD]
0006: RETURNVALUE T4
```
- source/ir/lifetime.c:8506-8513 (`dp_loc`): only a SYMREF lvalue destination (a global) becomes a followed
  location, so the STORE at 0003 into the frame slot of `s` records nothing (and the pre-pass, 8739-8740, adds only
  globals through `dp_loc`).
- source/ir/lifetime.c:8613-8615 (`dp_block`): a LOAD through a vreg lvalue (0005) gives its destination no state,
  so T4 is 0 and the RETURNVALUE check at 8551 does not fire.
The cause is read from the code and the IR, not confirmed by a patch.
Missing condition: a frame address written to a frame slot at a constant offset (another local's memory) and read
back from it must stay followed.
Related: dangling-block-address-stored-in-memory-not-followed.md is the same gap in the block-scope check
(`bs_block`, -Wdangling-pointer "scope has ended"); a fix there does not reach this dataflow.

## Regression lock
none

## Likely fix
Follow frame slots at a constant frame offset (a STORE whose address is `Addr[StackLoc[k]]` or a temp holding it) as
items, like the SYMREF globals of `dp_loc`, and give a LOAD from such a slot the slot's state.

**Fix complexity:** M
