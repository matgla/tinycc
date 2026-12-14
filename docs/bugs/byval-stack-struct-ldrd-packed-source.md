# place_stack_arg_struct loads a packed-member struct argument with LDRD

**Status:** open · **Severity:** correctness (runtime fault: unaligned LDRD, every level) · **Found:** 2026-12-07 (review of `try_inline_multi3`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

A struct passed by value on the stack, read from a member of a packed struct (so at an odd address), is copied with `LDRD`
when the struct type itself is word aligned.

## Reproducer

`out/byval_packed.c`, judged `o0`. Also `out/packed_member.c` and `out/pm2.c` (o0): there the struct `b` of `__multi3(TI a, TI b)` goes on the stack from a packed member (pm2.c is right at -O1, where the call is expanded inline).

```c
#include <stdio.h>
struct S { unsigned long long lo, hi; };
struct __attribute__((packed)) W { char c; struct S v; };
static struct W w;
__attribute__((noinline)) unsigned long long take(int a, int b, int c, int d, struct S s) { return s.lo + s.hi + a + b + c + d; }
__attribute__((noinline)) unsigned long long g(struct W *p) { return take(0, 0, 0, 0, p->v); }
int main(void) {
  w.v.lo = 0x123456789abcdef1ULL; w.v.hi = 3;
  printf("%llx\n", g(&w));
  return 0;
}
```

Output:
- clang (ASan/UBSan), clang -O2, gcc -O2: `123456789abcdef4`
- tcc `-O0`, `-O1`: no output, HardFault with CFSR=0x01000000 (UNALIGNED usage fault). In `g`: -O0 `adds r4, r1, #1; ldrd lr, r3, [r4]; ldrd lr, r3, [r4, #8]`, -O1 `adds r4, r0, #1; ldrd lr, r3, [r4]`

## Root cause

Pass: none (codegen; wrong at -O0). The cause below is read from the source and matches the disassembly.

Codegen, `source/backend/arch/arm/thumb/arm-thumb-call.c: place_stack_arg_struct`: `bool src_aligned = (src_align >= 4);`
(line 1131) asks only the type's alignment. `struct_src_addr_aligned4` in the same file (line 68) also rejects
`mop.underalign_hint`; this path does not. The `src_align >= 4` tests of the large-struct copy (lines 991 and 1021)
have the same shape (not judged).

Missing condition: the source address, not only the struct type, must be 4-byte aligned before LDRD/LDM.

## Regression lock

None.

## Likely fix

`src_aligned = src_align >= 4 && !mop->underalign_hint;`, and the same in the large-struct branch.

**Fix complexity:** S
