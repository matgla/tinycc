# A compound literal initializing a static bit-field is copied as whole bytes over its neighbours

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `init_putv`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`static struct S s = { (int){2}, (int){3}, (int){4} };` with bit-field members: each compound literal's bytes are
copied from the start of the field's storage unit, without its bit position or width, so each copy overwrites the
fields before it (and a neighbouring `char`).

## Reproducer
```c
#include <stdio.h>
struct S { unsigned a : 3; unsigned b : 5; unsigned c : 8; };
static struct S s = { (int){2}, (int){3}, (int){4} };
__attribute__((noinline)) static void show(struct S *p) { printf("%d %d %d\n", p->a, p->b, p->c); }
int main(void) { show(&s); return 0; }
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `2 3 4` |
| tcc -O0, -O1 | `4 0 0` |

Judge verdict `o0` (out/c.c); -O0 and -O1 run on QEMU through `tcc_run`. out/l.c,
`static struct { char c; int v : 9; int w : 7; } bf = { 'a', (int){100}, 5 };`: hosts `97 100 5`, tcc -O0/-O1
`100 0 5` (the copy for `v` overwrote `c`; `w`, a plain constant, is right). The numbers match a byte copy of
`(BIT_POS + BIT_SIZE + 7) / 8` bytes from byte 0 of the unit (a: 1 byte `2`, b: 1 byte `3`, c: 2 bytes `4 0`).

## Root cause
Pass: none (front end, static initializers, every level).
source/frontend/gen/init/initializer.c:init_putv: line 1051 sizes a bit-field as `(BIT_POS + BIT_SIZE + 7) / 8` bytes;
the compound-literal branch (1151-1162) then `memmove`s that many bytes of the literal to `sec->data + c` (1171). The
bit-field insertion (1200-1222) is only on the other branch.

Missing condition: the literal-copy branch is taken only for a destination that is not a bit-field.

## Regression lock
none

## Likely fix
Add `!(type->t & VT_BITFIELD)` to the test at 1151 and, for a bit-field, read the literal's value from its section
and insert it through the bit-field code at 1200.

**Fix complexity:** S
