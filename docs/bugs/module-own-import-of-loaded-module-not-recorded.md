# A module's `import x;` is left out of its interface when x was already loaded by an `#include`

**Status:** open · **Severity:** correctness (wrong output) · **Found:** 2026-12-08 (Sonnet review of `yasc_import`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A module that does `#include "x.h"` (whose text is `#pragma yasc import x`) and then `import x;` above its export
section: the `import x;` returns early because x is already loaded, so it is never recorded in the module's interface.
The interface lists only the quiet `~x` of the header, and importers of the module get none of the c_header macros of
x or of the modules x imports. The same module without the `#include` gives them.

## Reproducer
Files in the pack's `out/`: `t3.c`, `m.yc`, `x.h`, `x.yc`, `y.yc` (`t3.c` passes `-I` of that directory).

```c
// y.yc
#pragma yasc
module y;
#pragma yasc c_header begin
#define Y_MAC 5
#pragma yasc c_header end
export { constexpr int yk = 1; }
// x.yc
#pragma yasc
module x;
#pragma yasc c_header begin
#define X_MAC 7
#pragma yasc c_header end
export { import y; constexpr int xk = 2; }
// x.h
#pragma once
#pragma yasc import x
// m.yc
#pragma yasc
module m;
#include "x.h"
import x;
export { constexpr int mk = 4; }
// t3.c: module t3; import m; then prints X_MAC and Y_MAC under #ifdef (else "none")
```

| | output |
|---|---|
| `// expect:` lines | `X 7` / `Y 5` |
| tcc -O0 (`t3.c`, judge `o0`) | **`X none`** / **`Y none`** |
| control `t4.c` / `n.yc` (the same module without the `#include`), judge `same` | `X 7` / `Y 5` |

A front-end (preprocessor/module) fault: every -O level reads the same macros.

## Root cause
Pass: none (front end).
`source/frontend/gen/decl/module.c:yasc_import`: the `case 'D'` return (lines 7800-7806, module already loaded) comes
before `yasc_module_import_add(name, 0)` (lines 7849-7850), which records an import made above the export section.

Missing condition: the unit's own import above its export section is recorded whether or not the module is already loaded.

## Regression lock
None.

## Likely fix
Record the import (lines 7849-7850, with their `!via && s1->yasc_module && !yasc_section_closed` test and not for the
unit's own name) before the `switch` on `yasc_import_state`.

**Fix complexity:** S
