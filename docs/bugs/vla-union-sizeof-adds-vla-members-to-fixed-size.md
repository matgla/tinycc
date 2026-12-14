# `sizeof` of a union with a VLA member adds the member's runtime size to the fixed size instead of taking the largest

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-10 (verification of the Sonnet review of `vpush_type_size`) · **Reported by:** claude-opus-5-5 (program and verification)

## Summary
For a union with a VLA member (GNU extension), `vpush_type_size` computes `sizeof` as the union's static size plus
the runtime size of every VLA member. The static size already counts the VLA member as a 4-byte slot, and a union's
size is the largest member, not the sum; the result is not aligned to the union either. `union { int x; char v[n]; }`
with n = 10 gives 14 (gcc: 12), with n = 2 gives 6 (gcc: 4).

## Reproducer
`out/vun1.c` (stated output from gcc, `// expect:` lines):
```c
#include <stdio.h>
__attribute__((noinline)) void f(int n)
{
  union U { int x; char v[n]; } u;
  union V { char c; char v[n - 1]; } w;
  u.x = 0;
  w.c = 0;
  printf("%d %d\n", (int)sizeof(u), (int)sizeof(w));
}
int main(void) { f(10); f(2); f(4); return 0; }
```

| | output |
|---|---|
| gcc x86_64 -O0 (host); arm-none-eabi-gcc -O2 for `U` (asm read: `max(n, 4)` rounded up to 4) | `12 9` / `4 1` / `4 3` |
| tcc -O0, -O1, -O2, -Os (QEMU, `tcc_run`; judge verdict `o0`) | `14 13` / `6 5` / `8 7` |

`V` (a `char` and `char v[n-1]`) gives 4 + (n-1): the 4 is the static size, i.e. the VLA member's slot.

## Root cause
Pass: none (front end).
source/frontend/gen/type/size.c:265-276 (`vpush_type_size`, union branch, whose comment says "the largest member"): `vpushs(type->ref->c)` (line 269) and then
`gen_op('+')` of each VLA member's runtime size. `struct_layout` (source/frontend/gen/decl/struct.c:199) leaves VLA
members of a union to the ordinary path, where the VLA type has the size of its runtime-size slot, so `ref->c`
already counts it (shown by `V`: 4 + 9 = 13). There is no maximum and no rounding to the union's alignment
(`ref->r`).
Missing condition: the union's size is the maximum of its fixed members' size and each VLA member's runtime size,
rounded up to the union's alignment; the VLA members' slot must not count in the fixed part.

## Regression lock
none

## Likely fix
In the union branch push the largest fixed (non-VLA) member size, then for each VLA member take the maximum with
its runtime size (compare and select, or `gen_op` max via a conditional), and round up to `ref->r`.

**Fix complexity:** S
