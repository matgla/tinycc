# Parameter `int (*v)[n]`: the VLA row size is never computed, `sizeof *v` / `v[1]` read an unwritten slot

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `type_decl`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A pointer-to-VLA parameter written `int (*v)[n]` gets a VLA size slot but no code stores `n * sizeof(int)` into it
at function entry. `sizeof *v` and every `v[i]` read garbage from the stack; the program faults. `int v[][n]` and
local `int (*m)[n]` are right.

## Reproducer
```c
#include <stdio.h>
static int g[2][3] = {{1,2,3},{4,5,6}};
__attribute__((noinline)) static int f(int n, int (*v)[n]) { return (int)sizeof *v + v[1][0]; }
int main(void){ printf("%d\n", f(3, g)); return 0; }
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `16` |
| tcc -O0, -O1, -O2, -Os | exit 1, HardFault (BFAR=0x00FFFFF8) |

-O1 code of `f` (no store to `[sp, #4]` before the load):
```
sub  sp, #8
mov  r0, r1
ldr  r2, [sp, #4]
adds r1, r0, r2
ldr  r3, [r1, #0]
adds r0, r2, r3
add  sp, #8
bx   lr
```
`out/m.c`, `out/h.c` (`int (* const p)[3], int n, int (*v)[n]`) and `out/e.c`, `out/f.c` (which call such a
function first) HardFault the same way at -O0 and -O1.

## Root cause
Pass: none (front end).
source/frontend/gen/decl/declarator.c:1862: `post_type(post, ad, ..., td & ~(TYPE_DIRECT | TYPE_ABSTRACT |
TYPE_NESTDECL))` keeps TYPE_PARAM also when `post != type`, i.e. for the `[n]` that is the target of the pointer, not
the parameter's outermost derivation. `post_type` then treats it as a parameter array (decayed, outer VLA size not
kept), so the size computation is not emitted. This mechanism is read from the source; the missing store is shown by
the disassembly above.
Missing condition: `post_type` gets TYPE_PARAM only for the parameter's outermost derivation (`post == type`).

## Regression lock
none

## Likely fix
At declarator.c:1862 clear TYPE_PARAM when `post != type` (check `[static]` / qualifier handling in `post_type` and
its inner-VLA branch).

**Fix complexity:** S
