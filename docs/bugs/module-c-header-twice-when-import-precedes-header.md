# `import f;` then `#include <f.h>` (f's generated C header) defines f's c_header functions twice

**Status:** open · **Severity:** correctness (rejects valid code) · **Found:** 2026-12-08 (Sonnet review of `yasc_import`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification, report)

## Summary
A module f with a `static inline` function in a c_header block. A unit that imports f (directly, or through a module
that re-exports it) and afterwards `#include`s f's C header written by `tcc -fmodule-header` is rejected:
"redefinition of 'f_fn'". The other order (`#include <f.h>` first, then the import) compiles. The import pastes the
c_header text into the unit, and nothing stops the header's own copy of the same text.

## Reproducer
Files in the pack's `out/r/`: `f.yc`, `g.yc`, `a.c`, `b.c`, `c.c`. Run with armv8m-tcc only: the judge refuses
non-standard headers (`out/t5.c`, `t6.c`, `t7.c` were `rejected: forbidden: header`).

```c
// f.yc
#pragma yasc
module f;
#pragma yasc c_header begin
static inline int f_fn(void) { return 9; }
#pragma yasc c_header end
export { constexpr int fk = 1; }
// g.yc
#pragma yasc
module g;
export { import f; constexpr int gk = 1; }
// c.c
#pragma yasc
import f;
#include <f.h>
int u(void){return f_fn();}
```

```
armv8m-tcc -ccompat -I. -c f.yc -fmodule-header=h -o f.o
armv8m-tcc -ccompat -I. -c g.yc -o g.o
armv8m-tcc -ccompat -I. -Ih -c c.c -o c.o
```

| unit | armv8m-tcc (any -O) |
|---|---|
| `c.c` (`import f; #include <f.h>`) | `h/f.h:6: error: redefinition of 'f_fn'` / `f.yc:3: note: previous declaration` |
| `b.c` (`import g; #include <f.h>`, g re-exports f) | the same error |
| `a.c` (`#include <f.h>` then `import g;`) | compiles |

The generated `h/f.h` holds the block under its guard `YASC_MODULE_F_H`, followed by `#pragma yasc import f` under
`#ifdef __YASC__`.

## Root cause
Pass: none (front end).
`source/frontend/gen/decl/module.c:yasc_import`: when the import comes through the header (`via` is `""`, lines
7976-7979) the blocks are skipped because the header text holds them already. When the import comes first (lines
7981-7989) the blocks are pasted, and a later `#include` of the header reaches `#pragma yasc import f`, which returns at
`case 'D'` (7800-7806), but the header's own copy of the block (above the pragma) has already been read.
Missing condition: once f's c_header text reached the unit through an import, f's own C header must add nothing more.

## Regression lock
None.

## Likely fix
When an import pastes a module's c_header blocks, also define the guard macro of its generated C header
(`YASC_MODULE_<NAME>_H`), so a later `#include` of that header is empty; or keep a per-unit "c_header seen" mark that
the header honours.

**Fix complexity:** S
