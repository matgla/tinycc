# `volatile int __attribute__((vector_size(16))) v`: the qualifier goes to the element, the vector is unqualified

**Status:** open · **Severity:** correctness (wrong code at every level) · **Found:** 2026-12-07 (Sonnet review of `parse_btype_body`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
When `vector_size` wraps the parsed base type, the element type is built from `t & ~VT_STORAGE`, qualifiers
included, and only the storage bits are put back on the vector. So `volatile` / `const` written in the specifiers
qualify the element and the vector object itself is unqualified. GCC qualifies the vector (as with a qualified
vector typedef, which tcc gets right).

## Reproducer
```c
#include <stdio.h>
typedef int v4 __attribute__((vector_size(16)));
int main(void)
{
  volatile int __attribute__((vector_size(16))) v = {1};
  printf("%d\n", _Generic(&v, volatile v4 *: 1, v4 *: 2, default: 3));
  return 0;
}
```

| | output |
|---|---|
| gcc, clang | `1` |
| tcc -O0, -O1, -O2, -Os | `3` |

Run on QEMU (mps2-an505, `tcc_run`). The pack's `out/vec.c` (`const` too) and the fourth line of `out/c.c` (judge
verdict `o0`) show the same. Whether optimisers drop accesses to such a "volatile" vector was not tested.

## Root cause
Pass: none (front end).
- source/frontend/gen/decl/btype.c:936-942: `CType elem = {t & ~VT_STORAGE, type->ref}; make_vector_type(type, &elem, ...); type->t |= storage;`
Missing condition: the qualifiers (VT_CONSTANT, VT_VOLATILE) belong on the vector type, not on its element.

## Regression lock
none

## Likely fix
Build `elem` from `t & ~(VT_STORAGE | VT_CONSTANT | VT_VOLATILE)` and restore those qualifier bits on `type->t`
together with the storage bits.

**Fix complexity:** S
