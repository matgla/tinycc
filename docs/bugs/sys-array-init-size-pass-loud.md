# A system header's macro in the initializer of an array of unspecified size is not quiet (the alloc-1 replay of the saved initializer is not asked for its ranges)

**Status:** open · **Severity:** wrong diagnostic (false warning; -O0 and -O1 differ for a file-scope array) · **Found:** 2026-12-10 (Sonnet review of `pp_sys_tok`, xs_state group, tccpp.c) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A warning about the expansion of a macro a system header defines is quiet (gcc, `-Wsystem-headers` off). It is not
when the macro is in the initializer of an array whose size the initializer decides (`int a[] = {...}`):
`decl_initializer_alloc` (init/alloc.c) saves the initializer with `skip_or_save_block` (which records the string's
system ranges through `tok_str_sys_save`) and parses it, both the size pass and the real pass, from a replay
`begin_macro(init_str, 1)`. `pp_sys_tok` consults a saved string's ranges only for `alloc >= 2` (through `m->src`),
so the replay's own ranges are never read and the warning is given as if the user had spelled the tokens.
A local array: every level. A file-scope static: -O0 only, because at -O1 and up `-fdrop-unused-statics` defers it
and emits it later from a borrowed view (alloc 2, `m->src` set), which is quiet.

## Reproducer
`out/sys-array-init-size-pass-loud.c` (the system header is the file itself, included once, with
`#pragma GCC system_header` in the included copy):

```c
// diag: -Wall
#ifndef SYSPART
#include <stdio.h>
#define SYSPART
#include __FILE__
static int a1[] = {S_SH(1), 5};
__attribute__((noinline)) int k1(int v)
{
  int l1[] = {S_SH(v), 7};
  return l1[1] + a1[0];
}
int main(void)
{
  printf("%d\n", k1(1));
  return 0;
}
#else
#pragma GCC system_header
#define S_SH(x) ((x) << 40)
#endif
```

| | diagnostics |
|---|---|
| gcc -Wall (expected) | none (the shift is spelled in a system macro) |
| tcc -O0 (judge `o0`) | `6: left shift count >= width of type`, `9: left shift count >= width of type` |
| tcc -O1, -O2, -Os | `9: left shift count >= width of type` |
| tcc -O0 -fdrop-unused-statics | `9` only |
| tcc -O1 -fno-drop-unused-statics | `6` and `9` |

With a size (`int a1[2] = ...`, `int l1[2] = ...`) both are quiet at -O0 and -O1. `out/p7.c` lines 18 and 22 and
`out/p8.c` are the same bug.

## Root cause
Pass: none (preprocessor, diagnostics). tccpp.c `pp_sys_tok`, line 468: `if (m->alloc >= 2)` is the only branch that
reads a saved string's ranges, and only those of `m->src`. init/alloc.c `decl_initializer_alloc` line 750
`begin_macro(init_str, 1)` replays the string `skip_or_save_block` saved, whose ranges are keyed on `init_str` itself
(initializer.c:100 `tok_str_sys_save(*str, sys)`); alloc 1 falls to `if (m->sys)`, 0 for a saved string, and the
answer is 0. The -O level dependence is shown by the -f[no-]drop-unused-statics runs above; that the deferred static
is emitted through the alloc-2 view (decl.c:2145) is read from the source, not traced.
(The same holds for the clone `size_array_from_saved_init`, decl.c:1914-1923, replays with alloc 1, but that size
pass gives no warning in this program.)

Missing condition: a replayed string with alloc 1 must be asked for its own ranges (`sys_ranges_find(m)`).

## Regression lock
none (tests/ir_tests/test_system_header_macro.py has no unsized array).

## Likely fix
In `pp_sys_tok` take `r = m->src ? sys_ranges_find(m->src) : sys_ranges_find(m)` for any saved replay (`m->alloc >= 1`;
`alloc == 0` strings are live macro expansions and keep the xs path), checking that a replay with no ranges still
answers 0 as now.

**Fix complexity:** S
