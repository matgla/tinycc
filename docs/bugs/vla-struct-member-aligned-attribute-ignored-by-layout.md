# `aligned(N)` on a VLA member of a struct is ignored by the static layout (member offset and sizeof wrong)

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-10 (Sonnet review of `vpush_vla_struct_offset`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
In a struct with a VLA member (GNU extension) that carries `__attribute__((aligned(8)))`, tcc places the member at
the offset of its element alignment only (offset 1 after a `char`), and the struct's alignment is not raised either.
The runtime walk used for the following members and for `sizeof` (`vpush_vla_struct_offset`) does honour the
attribute, so `&w.y` (static, 1) and `&w.z` (runtime, after an 8-aligned `y`) disagree, and `sizeof` misses the tail
padding to 8. gcc lays the member out at offset 8 and gives the struct alignment 8.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) void g(int n)
{
  struct W { char c; char y[n] __attribute__((aligned(8))); char z; } w;
  printf("%d %d %d\n", (int)sizeof(w), (int)((char*)&w.y - (char*)&w), (int)((char*)&w.z - (char*)&w));
}
int main(void){ g(3); g(1); return 0; }
```

| | output |
|---|---|
| gcc -O0 (host; clang rejects VLA members) | `16 8 11` / `16 8 9` |
| tcc -O0, -O1, -O2, -Os (QEMU, `tcc_run`) | `12 1 11` / `10 1 9` |

The pack's out/a2.c (stated output from gcc, `// expect:` lines) got the judge verdict `o0`; only its aligned-VLA
lines differ (int[n][m], short[n]/long long[m], double[n] members match gcc).

## Root cause
Pass: none (front end, record layout).
source/frontend/gen/decl/struct.c:199-216 (`struct_layout`, VLA branch): the offset `c` and `maxalign` use only
`vla_elem_align(&f->type)`; `f->a.aligned` is never read there (the non-VLA path reads it at line 223). So `f->c`
for the member is 1 and the struct's `r` stays 1. `vpush_vla_struct_offset` (source/frontend/gen/type/size.c:219-225)
raises the field alignment to the attribute, so the members after it are at runtime-correct offsets, while the final
padding at size.c:241-247 uses the too-small `ref->r`.
Missing condition: the VLA member's static offset and the struct's alignment must include its `aligned` attribute,
as `vpush_vla_struct_offset` already does.

## Regression lock
none

## Likely fix
In the VLA branch of `struct_layout`, compute `a = f->a.aligned ? 1 << (f->a.aligned - 1) : 0` and raise `vla_align`
to it before aligning `c` and updating `maxalign` (also honour `packed` the same way as the fixed-size path, if any).

**Fix complexity:** S
