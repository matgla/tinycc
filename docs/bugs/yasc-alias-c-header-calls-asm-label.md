# The C header macro of an alias of an `__asm__`-named function calls the linker name, which C does not declare

**Status:** open · **Severity:** correctness (rejects valid; wrong result through implicit int) · **Found:** 2026-12-13 (Sonnet review of `yasc_alias_decl`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
When the target has an asm label, `c_target` becomes that label and the header gets `#define NAME(P) LABEL(P)`.
The header declares the target under its C name only.

## Reproducer
`out/hm.yc`:

```c
module hm;
export public {
  long long wide(int x) __asm__("wide_impl");
  alias long long wide2(int x) = wide;
}
long long wide(int x) { long long y = x; return y << 32; }
```

`-fmodule-header=inc` writes:

```c
long long wide(int x) __asm__("wide_impl");
#define wide2(x) wide_impl(x)
```

`out/use.c`: `#include "hm.h"` and `long long f(void) { return wide2(1); }`

| compiler | result |
|---|---|
| gcc | error: `implicit declaration of function 'wide_impl'` |
| armv8m-tcc -ccompat | warning: `implicit declaration of function 'wide_impl'`; the call returns `int`, sign-extended with `asrs r1, r0, #31`: the 64-bit result is lost |
| armv8m-tcc (default) | correct: the header imports the module instead of using the macro |

The header's C part pasted into one program (`printf("%llx", wide2(1))`, run with -w on QEMU) prints `0` at -O0 and -O1;
calling `wide(1)` prints `100000000`.

The expected macro is `#define wide2(x) wide(x)`.

## Root cause
`source/frontend/gen/decl/module.c:yasc_alias_decl`, lines 2909-2910: `c_target = ad->asm_label;` uses the linker
name as a C identifier (printed at lines 2945-2946).

Missing condition: the macro must name an identifier that the C header declares.

## Regression lock
None.

## Likely fix
Keep `c_target = target`: the alias of an alias is then a macro of a macro, which C expands.

**Fix complexity:** S
