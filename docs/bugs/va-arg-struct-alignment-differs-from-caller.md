# va_arg aligns a pack(4) struct with a long long member to 8, the caller passes it 4-aligned

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `thumb_build_call_layout_from_ir`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
For a struct whose own alignment is below its members' natural one (`#pragma pack(4)`, or a member typedef'd
`aligned(4)`), the call places it 4-aligned (arm-none-eabi-gcc -O1 also puts it in r1,r2, for both forms, named and variadic) but `va_arg` rounds `ap` up to 8.

## Reproducer
`out/i.c` (pack form; `out/f.c` is the typedef form):

```c
#include <stdio.h>
#include <stdarg.h>
#pragma pack(push, 4)
struct F { long long x; };
#pragma pack(pop)
__attribute__((noinline)) void v(int k, ...)
{
  va_list ap; va_start(ap, k);
  struct F f = va_arg(ap, struct F);
  int w = va_arg(ap, int);
  va_end(ap);
  printf("%lld %d\n", (long long)f.x, w);
}
__attribute__((noinline)) void run(long long b, int w) { struct F f = {b}; v(0, f, w); }
int main(void) { run(123456789014LL, 14); return 0; }
```

| build | output |
|---|---|
| hosts (judge) | `123456789014 14` |
| tcc -O0 | `60129542172 -2147482092` |
| tcc -O1, -O2, -Os | `60129542172 -1097262570` (second word is stack garbage) |

Judge verdict `o0` (`out/f.c`, `out/f2.c`, `out/a.c` too). At -O1 `run` passes `f` in r1,r2 and `w` in r3; `v` computes
`ap = (r7+52 + 7) & ~7`, i.e. the r2 slot, and reads `f` from r2:r3. The same struct as a named parameter is right
(`out/g.c`, every level).

## Root cause
`source/frontend/gen/expr/primary.c:1557` (va_arg) sets `va_align = compute_aapcs_natural_alignment(&type)`
alone. The caller (`arm-thumb-callsite.c:245`, thumb_build_call_layout_from_ir) and the named callee
(`source/ir/gen/params.c:208`) both take the minimum of that and `type_size`'s alignment.
Missing condition: va_arg uses the same alignment the call used to place the argument.

## Regression lock
none

## Likely fix
Take the minimum of the two alignments in va_arg, as the other two sites do.

**Fix complexity:** S
