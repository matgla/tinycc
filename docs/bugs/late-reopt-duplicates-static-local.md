# Late re-optimization defines a function's static locals a second time

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `tccgen_compile`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`gen_late_reopt_functions` erases the function's code and replays its tokens. The replay allocates every block-scope
`static` again and leaves the first object in its data section. An object that is observable without a reference from
the function (a `used` entry of a linker section) then exists twice.

## Reproducer
`out/d4.c` (the pragma keeps the GC from hiding it; see `gc-drops-used-static-local.md`):
```c
#include <stdio.h>
#ifdef __TINYC__
#pragma comment(option, "-fno-drop-unused-statics")
#endif
extern const int __start_myset[], __stop_myset[];
static int dead;
void reg(int v)
{
  static const int entry __attribute__((section("myset"), used)) = 7;
  dead = v;
}
int main(void)
{
  const int *volatile b = __start_myset, *volatile e = __stop_myset;
  const int *p;
  int n = 0, s = 0;
  reg(1);
  for (p = b; p != e; p++) { n++; s += *p; }
  printf("%d %d\n", n, s);
  return 0;
}
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan), tcc -O0 | `1 7` |
| tcc -O1, -O2, -Os | `2 14` |

Judge verdict `hit`. The write-only `dead` is what flags `reg` for re-compilation. `objdump -s -j myset` shows
`07000000 07000000` at -O1/-O2/-Os; with `(void)v;` in place of `dead = v;` it is one `07000000` (so the write to `dead` is what sends `reg` to the replay). With default options the GC erases both copies instead (the other report).

## Root cause
Pass: late reopt. `source/frontend/gen/inline/emit.c:370`, `gen_late_reopt_functions` (`gen_function(sym)` on the
replayed body); only the text range is erased first.

Missing condition: a replayed body binds its static locals to the objects of the first compile (or the first ones are
removed).

## Regression lock
None.

## Likely fix
Remember the static locals' ELF symbols per saved body and reuse them on replay, or do not re-compile a body that has
a static local (`inline_body_has_static_local`).

**Fix complexity:** S
