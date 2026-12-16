# `packed` on a typedef (which GCC ignores) packs every struct member declared with it

**Status:** open · **Severity:** correctness (wrong struct layout, ABI) · **Found:** 2026-12-16 (review of `parse_btype_body`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-sonnet-5-5 (verification)

## Summary
`typedef int PI __attribute__((packed));` is ignored by GCC and clang (with a warning). tcc records `packed` on the
typedef's `Sym`, and the typedef-name path of `parse_btype_body` merges it into the declaration's `AttributeDef`, so a
member of type `PI` (scalar or array) is laid out packed.

## Reproducer
`out/h.c` (judge: `o0`):
```c
#include <stdio.h>
typedef int PI __attribute__((packed));
struct O { char a; PI m; char b; PI n[2]; };
__attribute__((noinline)) int get(struct O *o) { return o->m + o->n[1]; }
int main(void)
{
  struct O o = {1, 1000, 2, {3, 4}};
  printf("%d %d %d\n", (int)sizeof o, (int)_Alignof(struct O), get(&o));
  return 0;
}
```
Hosts: `20 4 1004`. tcc -O0: `14 1 1004`. A front-end fault, not an optimizer pass. `__attribute__((packed)) typedef int PJ;`
does the same (`out/b.c`: offset 1 and size 5 where the hosts give 4 and 8).

## Root cause
`source/frontend/gen/decl/btype.c:898`, `parse_btype_body`: `sym_to_attr(ad, s)` → `merge_symattr` does
`sa->packed |= sa1->packed`.
Missing condition: a typedef's `packed` must not reach the declarations that name the typedef.

## Regression lock
None.

## Likely fix
Do not record `packed` on a typedef's `Sym` (or clear `ad->a.packed` of what the typedef merge added). `weak` and
other bits merged the same way deserve a look (not tested).

**Fix complexity:** S
