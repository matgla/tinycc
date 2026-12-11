# A wide unsigned bit-field in float arithmetic: the result is masked with `&` as if it were an integer

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of gen_op_impl) · **Reported by:** claude-sonnet-5-5

## Summary

`s.a + d` with `s.a` an `unsigned long long` bit-field of 33..63 bits and `d` a `double` yields 0 (`d + s->a`, `s.a * d`, `s.a / d` too; the `float` forms
happened to work). Verdict `o0`: tcc -O0 differs from the hosts; other levels not run separately.

## Reproducer

```c
#include <stdio.h>
struct B { unsigned long long a:40; };
__attribute__((noinline)) double f1(unsigned long long v, double d) { struct B s; s.a = v; return s.a + d; }
int main(void) { printf("%f\n", f1(0x12345678ULL, 1.5)); return 0; }
```

Hosts `305419897.500000`, tcc -O0 `0.000000`. Programs: `out/b1.c`, `out/a1.c`, `out/h1.c`.

## Root cause

source/frontend/gen/op/op.c:gen_op_impl lines 1169-1198 set `bf_trunc_size` from the bit-field operand without looking at the other operand; lines 1331-1343 then run gen_opif for a
float result and still `gen_opic('&')` the (floating) result with `(1<<bf_trunc_size)-1`.

Missing condition: `bf_trunc_size` applies only when the result type is an integer (`!is_float(t)`).

## Likely fix

Add `&& !is_float(t)` to the test at line 1339 (or zero bf_trunc_size when combtype is float).

**Fix complexity:** S

## Second way

(for docs/bugs/bitfield-trunc-mask-on-float-result.md; found 2026-12-07, Sonnet review of `gen_op_impl`; reported by
Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification))

The same `bf_trunc_size` mask, reached by a bit-field of a bit-precise type instead of a floating result. A bit-field
`unsigned _BitInt(40) f : 36` has type `unsigned _BitInt(40)` (C23 6.7.2.1: a bit-precise bit-field is not promoted
to a field-width type), so `s->f + s->f` wraps at 40 bits. tcc masks the result to the 36-bit field width, as it does
for an `unsigned long long` bit-field.

```c
#include <stdio.h>
struct S { unsigned _BitInt(40) f : 36; };
__attribute__((noinline)) void f(struct S *s, unsigned _BitInt(40) y){
  unsigned _BitInt(40) a = s->f + s->f;
  unsigned _BitInt(40) b = s->f + y;
  unsigned _BitInt(40) c = s->f << 3;
  printf("%llx\n", (unsigned long long)a);
  printf("%llx\n", (unsigned long long)b);
  printf("%llx\n", (unsigned long long)c);
}
int main(void){ struct S s; s.f = 0xfffffffffULL; f(&s, 5); return 0; }
```

| | output (a, b, c) |
|---|---|
| gcc, clang (ASan, UBSan) | `1ffffffffe` `1000000004` `7ffffffff8` |
| tcc -O0, -O1, -O2, -Os | `ffffffffe` `1000000004` `ffffffff8` |

Judge verdict `o0` (out/c.c); every level run on QEMU through `tcc_run`. `b` is right because its other operand `y`
is a plain 64-bit-backed operand, which sets `wide64` and skips the mask (op.c:1183-1188).

Cause (by reading): source/frontend/gen/op/op.c:gen_op_impl, lines 1189-1204 set `bf_trunc_size` for an unsigned
`VT_LLONG` bit-field of 33..63 bits when no operand is a full 64-bit value, without testing for a bit-precise type;
lines 1347-1351 then `&` the result with `(1 << bf_trunc_size) - 1`. Missing condition: neither operand is
bit-precise (`!IS_BITINT(t1)`, `!IS_BITINT(t2)`) for the C11 6.7.2.1p10 width rule. The main report's fix
(`!is_float(t)`) does not cover this; both conditions belong in the same test.
