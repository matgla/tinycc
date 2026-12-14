# Discarding a volatile `_Complex` reads only its real part; a volatile vector is not read at all

**Status:** open · **Severity:** correctness (dropped volatile access, every level) · **Found:** 2026-12-13 (Sonnet review of `gen_cast`) · **Reported by:** Sonnet 5.5 (Claude Code) (read from the source), claude-opus-5-5 (program and verification)

## Summary
`(void)vz;` and `vz;` on a `volatile _Complex double` load the real part and not the imaginary part. `(void)vv;` and
`vv;` on a `volatile` vector load nothing. C 5.1.2.3p6: a volatile access is observable behaviour. The output-comparing
judge cannot see it; the disassembly can.

## Reproducer
`out/voidvol.c` (compile only):
```c
volatile _Complex double vz; volatile double vd;
typedef int v4 __attribute__((vector_size(16))); volatile v4 vv;
void a(void){ (void)vz; }
void b(void){ (void)vd; }
void c(void){ (void)vv; }
void a2(void){ vz; }
void c2(void){ vv; }
```

| function | arm-none-eabi-gcc -O2, clang -O2 (cortex-m33) | tcc -O0 and -O1 |
|---|---|---|
| `a`, `a2` | loads of bytes 0-7 and 8-15 | one `ldrd r0, r1, [r3]`: bytes 0-7 |
| `b` | one 8-byte load | one 8-byte load (right) |
| `c`, `c2` | four word loads | `bx lr` only |

## Root cause
Pass: none (front end).
- complex, `(void)`: source/frontend/gen/type/cast.c:586-592 (`gen_cast`) sends every non-constant complex operand to
  `gen_cast_complex_runtime` before the void test; its complex-to-real arm (330-336) strips `VT_COMPLEX` and casts the
  real element to void, so line 687 loads that element only.
- vector, `(void)`: the mandated read at cast.c:687-690 excludes `sbt_bt == VT_STRUCT`, which a vector is (`gv_discarded_volatile` says structs are
  left alone on purpose; a `volatile struct` discarded by `(void)s` or `s;` loads nothing either).
- the expression statement (`vz;`, `vv;`) goes through `gv_discarded_volatile` (source/frontend/gen/value/vstack.c:132),
  a second copy of the same test.
Missing condition: the discarded read covers the whole object, whatever its representation.

## Regression lock
none

## Likely fix
In `gen_cast`, take a void destination before the complex dispatch; share one helper with `gv_discarded_volatile` that
loads both parts of a `_Complex` and every word of a vector.

**Fix complexity:** S
