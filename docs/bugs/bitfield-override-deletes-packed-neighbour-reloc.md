# Overriding or later initializing a packed bit-field deletes the relocation of the pointer after it

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `decl_designator`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
For a bit-field, `decl_designator` deletes relocations over `type_size` of the field's type, not over the bytes the
field's bits occupy. In a packed struct those bytes can hold the next member.

## Reproducer
`out/b.c`:
```c
#include <stdio.h>
int x = 11;
struct __attribute__((packed)) S { int a : 3; int *p; };
static struct S s = { .p = &x, .a = 1 };
__attribute__((noinline)) int get(struct S *q) { return q->p ? *q->p : -1; }
int main(void) {
  printf("%d\n", s.a);
  printf("%d\n", get(&s));
  return 0;
}
```
Hosts: `1 11`. tcc -O0: `1 -1` (judge verdict `o0`; front end, no pass involved); -O1 and -O2 the same (`tcc_run`).
Control `out/b_ctl.c` (`.a` written first) matches the hosts.

## Root cause
Pass: none (front end).
`source/frontend/gen/init/initializer.c: decl_designator`, lines 927-935.
Missing condition: for a bit-field the deleted range must be the bytes holding its bits (none can hold a relocation).

## Regression lock
none

## Likely fix
Skip `decl_design_delrels` when `type->t & VT_BITFIELD`.

**Fix complexity:** S
