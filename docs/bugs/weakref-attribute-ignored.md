# weakref is ignored: the declared name becomes a new zero-filled static instead of an alias of its target

**Status:** open · **Severity:** correctness (wrong code; the only diagnostic is a -Wall/-Wunsupported warning) · **Found:** 2026-12-07 (Sonnet review of `tcc_ir_opt_dead_static_store_elim`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`static T w __attribute__((weakref("s")));` is accepted silently by default; only with -Wall (`warn_unsupported`) does tcc print `warning: 'weakref' attribute ignored`. `w` is then
emitted as an ordinary static object of its own (`nm`: `b w` next to `d s`), so reads of `w` do not see `s`. At -O2 the
read folds to 0. The fault is in the front end, not in any optimization pass.

## Reproducer
`~/.cache/tinycc-review/fsec/sonnet55/dead_static_store__tcc_ir_opt_dead_static_store_elim/out/wref.c`, judged "o0":
```c
#include <stdio.h>
static int s = 1;
static int w __attribute__((weakref("s")));
__attribute__((noinline)) void set(int v) { s = v; }
__attribute__((noinline)) int get(void) { return w; }
int main(void) { set(5); printf("%d %d\n", get(), s - s); return 0; }
```
| | output |
|---|---|
| hosts | `5 0` |
| tcc -O0, -O2 | `0 0` |

`arm-none-eabi-nm` of the -O0 object: `d s`, `b w` (two objects).

## Root cause
Pass: none (front end). `weakref` has no handling under source/, so it falls to the generic unknown-attribute path,
`source/frontend/gen/decl/attribute.c:899` (`tcc_warning_c(warn_unsupported)("'%s' attribute ignored", ...)`). Missing condition: an attribute that changes which object a name denotes
must be implemented or rejected, not ignored.

## Regression lock
none.

## Likely fix
Implement `weakref("t")` as a weak alias of `t`, or make it a hard error.

**Fix complexity:** S (as an error) / M (as an implementation)
