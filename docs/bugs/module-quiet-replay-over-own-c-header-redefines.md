# A quietly loaded module replays its c_header over its own C header: `import z;` fails with "redefinition" when z #includes it

**Status:** open · **Severity:** correctness (rejects valid code) · **Found:** 2026-12-14 (Sonnet review of `yasc_import`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
Module x has a `static inline` function in a c_header block. Module z `#include`s x's generated header in its export
section. A unit that only does `import z;` is rejected: "redefinition of 'x_fn'". The unit imports nothing else and
includes nothing. z itself compiles, and a unit that includes x.h directly compiles.

The judge cannot run it: it copies one file, and this needs modules. Verified with armv8m-tcc only (no verdict).
There is no host compiler for yasc; the controls are tcc's own (`b.c`, `z.yc`).

## Reproducer
Files in `out/r1/`.

```c
// x.yc
#pragma yasc
module x;
export public
{
#pragma yasc c_header begin
static inline int x_fn(void) { return 9; }
#pragma yasc c_header end
  constexpr int xk = 1;
}
// z.yc
#pragma yasc
module z;
export public
{
#include "x.h"
  constexpr int zk = 3;
}
// a.c
#pragma yasc
module a;
import z;
int u(void) { return zk; }
// b.c (control)
#pragma yasc
module b;
#include "x.h"
int u(void) { return x_fn(); }
```

```
armv8m-tcc -ccompat -c x.yc -fmodule-header=$PWD/ -o x.o     # writes x.h
armv8m-tcc -ccompat -I. -c z.yc -o z.o
armv8m-tcc -ccompat -I. -c a.c -o a.o
```

| unit | -O0, -O1, -O2, -Os |
|---|---|
| `a.c` (`import z;`) | `x:15: error: redefinition of 'x_fn'` / `x.h:6: note: previous declaration of 'x_fn' was here` |
| `b.c` (`#include "x.h"`) | compiles |

Second route, files in `out/r3/`: y has the c_header function, x `#include`s `y.h` in its export section, z includes
`x.h`. `a.c` is `import z; import y;` and fails with `y:2: error: redefinition of 'y_fn'`. (`b.c` there, the other
order, fails too, but that is module-c-header-twice-when-import-precedes-header.md.)

## Root cause
Pass: none (front end). `source/frontend/gen/decl/module.c:yasc_import`.

z's interface lists x as `~x` (loaded quietly: no c_header text) and keeps `#include "x.h"`. The dependency loop
(7914-7930) loads x quietly, so `x->quiet` is set (8055). z's `#include` lines are parsed afterwards with
`yasc_import_quiet` back at 0 (8109). x.h supplies the block itself and then reaches `#pragma yasc import x`, which
takes `case 'D'` and calls `yasc_replay_c_header` (7803-7804): the block is read a second time.

The first-load path knows that a module's own header holds its blocks (`via && !via[0]`, 7976-7980). Neither the
replay test (7803) nor the `quiet` mark (8055) asks. The second route is the 8055 half: y is first loaded by the pragma
of y.h while a quiet load is in progress, so it is marked quiet although the header just gave its text, and a later
`import y;` replays it.

Missing condition: a module whose own C header has supplied its c_header blocks (`via` is `""`) is never replayed and
never marked quiet.

## Related
module-c-header-twice-when-import-precedes-header.md: the unit imports first and includes the header afterwards. Its
likely fix (define the header's guard when pasting) does not help here: the header is already being read when the
replay happens. module-quiet-replay-skips-dependencies.md: the replay does too little.

## Regression lock
None.

## Likely fix
At 7803, when `via && !via[0]`, clear `m->quiet` and do not replay. At 8055, add `&& !(via && !via[0])`.

**Fix complexity:** S
