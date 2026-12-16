# A label inside a statement expression of an initializer: "duplicate label" (template probe and size pass)

**Status:** open · **Severity:** rejects valid program (compile error) · **Found:** 2026-12-16 (review of `decl_initializer_alloc`) · **Reported by:** claude-sonnet-5-5

## Summary
`decl_initializer_alloc` parses some initializers twice: the `.rodata` template probe of a local array over 256 bytes,
and the size pass of an array of unspecified size. A label defined in a statement expression of the initializer stays
on the function's label stack after the first parse, and the second parse refuses it.

## Reproducer
`out/label.c` (template probe):
```c
#include <stdio.h>
__attribute__((noinline)) int f(int n)
{
  int a[80] = { ({ int s = 0, i = 0; again: s += n; if (++i < 3) goto again; s; }), 2, 3 };
  return a[0] + a[1] + a[2] + a[79];
}
int main(void) { printf("%d\n", f(5)); return 0; }
```
`out/label2.c` (size pass, struct element):
```c
#include <stdio.h>
struct P { int a, b; };
__attribute__((noinline)) int f(int n)
{
  struct P v[] = { ({ struct P p = {0, 1}; int i = 0; again: p.a += n; if (++i < 3) goto again; p; }) };
  return v[0].a + v[0].b + (int)(sizeof v / sizeof v[0]);
}
int main(void) { printf("%d\n", f(5)); return 0; }
```

| | output |
|---|---|
| hosts (clang ASan/UBSan, clang -O2, gcc -O2) | accept and run |
| tcc -O0, -O1, -O2, -Os | `label.c:4: error: duplicate label 'again'` / `label2.c:5: error: duplicate label 'again'` |

Judge verdict `error` for both. Controls: `int a[8]` (no probe, out/labelsmall.c) and `struct P v[1]` (no size pass,
out/label2ctl.c) are `same`.

## Root cause
Pass: none (front end).
- source/frontend/gen/init/alloc.c:542-544 (`decl_init_template`) parses under `nocode_wanted++`, then 603-604 rewinds
  for the real pass.
- source/frontend/gen/init/alloc.c:750-756 (`decl_initializer_alloc`): the `DIF_SIZE_ONLY` pass still parses array and
  struct elements (`parse_init_elem`, init/initializer.c), then the macro is rewound.
- source/frontend/gen/stmt/block.c:1525: the second parse finds the label already defined.

Missing condition: a parse of an initializer that is thrown away must leave no label (or other function-level state)
behind.

Sibling, other function: docs/bugs/auto-initializer-statement-expr-label-duplicate.md (`decl_auto_infer`).

## Regression lock
none

## Likely fix
Save `global_label_stack` before each throw-away parse and pop what it added (as that sibling report proposes), in both
places. For the probe, not probing an initializer that contains `({` would also do.

**Fix complexity:** M
