# A module first loaded through a quiet `~` import never gives its dependencies' c_header macros to a later `import`

**Status:** open · **Severity:** correctness (wrong output) · **Found:** 2026-12-08 (Sonnet review of `yasc_import`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A `~x` dependency (here: module z `#include`s `x.h`) loads x and everything x imports quietly, without c_header text.
A later `import x;` replays x's own c_header blocks only. The macros of y, which x imports in its export section, stay
missing. With the two imports in the other order they are there.

## Reproducer
Files in the pack's `out/`: `t1.c`, `x.yc`, `x.h`, `y.yc`, `z.yc` (`t1.c` passes `-I` of that directory). `y.yc`,
`x.yc`, `x.h` as in own-import-of-loaded-module-not-recorded.md (y defines `Y_MAC 5` in a c_header block; x defines
`X_MAC 7` and has `export { import y; ... }`; x.h is `#pragma yasc import x`).

```c
// z.yc
#pragma yasc
module z;
#include "x.h"
export { constexpr int zk = 3; }
// t1.c
#pragma yasc
module t1;
#include <stdio.h>
import z;
import x;
export public { int main(void); }
int main(void)
{
#ifdef X_MAC
  printf("X %d\n", X_MAC);
#else
  printf("X none\n");
#endif
#ifdef Y_MAC
  printf("Y %d\n", Y_MAC);
#else
  printf("Y none\n");
#endif
  return 0;
}
```

| | output |
|---|---|
| `// expect:` lines | `X 7` / `Y 5` |
| tcc -O0 (`t1.c`, judge `o0`) | `X 7` / **`Y none`** |
| `t2.c` (`import x; import z;`), judge `same` | `X 7` / `Y 5` |

A front-end (module) fault: every -O level reads the same macros.

## Root cause
Pass: none (front end).
`source/frontend/gen/decl/module.c:yasc_import`, lines 7803-7804: for a module loaded quietly (`m->quiet`) and now
imported for real, `yasc_replay_c_header` runs for `m` alone, not for the quietly loaded modules it imports.
Inference from the code (not run): line 8055, `loaded->quiet = yasc_import_quiet && c_header[0];`, marks a module
quiet only when it has c_header text of its own, so an x without blocks over a y with blocks would never be replayed at all.

Missing condition: when a quietly loaded module is imported for real, every quietly loaded module it imports
(transitively, through its export-section imports) replays its c_header too, dependencies first.

## Regression lock
None.

## Likely fix
Keep `quiet` set whether or not the module has c_header text, and make the replay walk `m->imports` (skipping `~`
entries, clearing `quiet` as it goes) before replaying `m` itself.

**Fix complexity:** M
