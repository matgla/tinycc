# -fsanitize=null: `&*p` with a null p (valid C, no access) traps at run time

**Status:** open · **Severity:** correctness (false sanitizer trap) · **Found:** 2026-12-10 (Sonnet review of `ubsan_deref`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
C11 6.5.3.2p3: `&*E` is `E`; neither `*` nor `&` is evaluated, so `&*p` with a null `p`
is defined and yields the null pointer. tcc -fsanitize=undefined emits the null test (and
the alignment test) in indir(), when the lvalue is formed and before it is known that an
`&` follows, so the program traps. clang/gcc UBSan hosts print 1. The same happens for
`&p[0]` / `&p[i]` with i == 0 (that is `p + 0`; defined by C2y N3322 and not diagnosed by
the hosts, though strictly C17 leaves null + 0 undefined).

## Reproducer
Judged programs out/b1.c (`&*p`), out/b3.c (`&*sp`, struct pointer), out/b2.c (`&p[0]`),
out/b4.c (`&p[i]`, i == 0), out/a1.c (all four); judge verdict `o0` for each.

```c
#include <stdio.h>
#ifdef __TINYC__
#pragma comment(option, "-fsanitize=undefined")
#endif
__attribute__((noinline)) int *f(int *p) { return &*p; }
int main(void) { int *n = 0; printf("%d\n", f(n) == 0); return 0; }
```

| build | output |
|---|---|
| hosts (clang ASan+UBSan, clang -O2, gcc -O2) | `1`, rc 0 |
| tcc -O0 | no output, rc 1 (HardFault, CFSR=0x00010000: UDF trap) |
| tcc -O1 / -O2 / -Os | no output, rc 1 (same trap) |

## Root cause
Pass: none (front end). source/frontend/gen/expr/indir.c:76-77 calls `ubsan_deref()`
(source/frontend/gen/op/ubsan.c:795) for every computed pointer as soon as indir() makes
the lvalue; ubsan_deref emits the `p == 0` test (ubsan.c:833-840) and the alignment test
right there. A following unary `&` (gaddrof) only strips VT_LVAL; the trap is already in
the code. Missing condition: the null / alignment test must be tied to an actual access
(load, store, member access through the lvalue), not to forming the lvalue that `&` then
takes the address of. (Inference, not run: `&*p` with a misaligned p traps the same way
through the alignment test.)

## Regression lock
none

## Likely fix
Defer the test: have ubsan_deref record it (the ubsan_pending table already keys records
by the pointer's vreg) and emit it when the lvalue is loaded / stored / used for a member
access; or have the unary `&` path (and `&p[i]`) skip it, e.g. by peeking for `&` before
indir() in unary(). Clang emits no check for `&*p` or `&a[i]`.

**Fix complexity:** M
