# The C header macro of an alias whose parameter has the target's name replaces the callee: `#define f(sub) sub(sub)`

**Status:** open · **Severity:** rejects valid (generated C header unusable) · **Found:** 2026-12-13 (review of `yasc_alias_decl`) · **Reported by:** claude-opus-5-5 (program, verification)

## Summary
The header macro `NAME(params) TARGET(args)` uses the alias's parameter names as macro parameters. When one is spelled
like the target, the preprocessor replaces the callee as well.

## Reproducer
`out/pn.yc`:
```c
module pn;
export public {
  int sub(int x);
  alias int f(int sub) = sub;
}
int sub(int x) { return x + 1; }
```
`armv8m-tcc -fmodule-header=inc -c pn.yc` writes `#define f(sub) sub(sub)`. `out/pnu.c`:
```c
#include "pn.h"
int u(void) { return f(5); }
```

| compiler | result |
|---|---|
| arm-none-eabi-gcc | error: `called object is not a function or function pointer` |
| armv8m-tcc -ccompat | error: `function pointer expected` |
| armv8m-tcc (default: imports the module, no macro) | compiles |

## Root cause
`source/frontend/gen/decl/module.c:yasc_alias_decl`, lines 2938-2976: `ptok[]` is printed unchanged on both sides of the
macro, and nothing compares it with `c_target`.

Missing condition: no macro parameter may have the target's name.

## Regression lock
none

## Likely fix
Print the macro's parameters under names of their own (`__a0`, `__a1`, ...), or only the one that equals `c_target`.

**Fix complexity:** S
