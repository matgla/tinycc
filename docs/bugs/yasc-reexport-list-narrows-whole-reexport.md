# yasc: a name list of a module in an export block narrows a whole re-export of the same module

**Status:** open · **Severity:** correctness (rejects valid code) · **Found:** 2026-12-08 (Sonnet review of `yasc_import_decl`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
In a module's export block, `import mw;` re-exports all of `mw`. When the same block also has `import mw: one;`
(before or after), importers of the module see only `one`: `uc.two()` is "module 'uc' has no export 'two'". For
imports of a unit, docs/yasc_modules.md says "a list and a plain `import M;` of the same module in one file: the wider
rule wins"; the re-export does the opposite. (The doc's next sentence, that a list in `export import` is an error, is
stale: lists in the export block are accepted and recorded, out/t7.c works.)

## Reproducer
`mw.yc`:
```c
module mw export public {
  inline int one(void) { return 1; }
  inline int two(void) { return 2; }
}
```
`uc.yc`:
```c
module uc export public {
  import mw: one;
  import mw;
}
```
`n1.c` (`-I` the directory of the modules):
```c
#pragma yasc
#include <stdio.h>
import uc;
int main(void) { printf("%d %d\n", uc.one(), uc.two()); return 0; }
```
`ua.yc` with the two imports in the other order and `t3.c` (the same importer of `ua`) give the same error.

| | expected | tcc -O0 |
|---|---|---|
| n1.c | `1 2` | `n1.c:9: error: module 'uc' has no export 'two'` |
| t3.c | `1 2` | `t3.c:8: error: module 'ua' has no export 'two'` |

Judge verdict `error` for both.

## Root cause
Pass: none (front end). `source/frontend/gen/decl/module.c`, `yasc_import_decl` 528-551: an import with a list in the
export block appends `"M\0one"` to `yasc_reexp_lists`; a plain `import M;` in the same block only calls
`yasc_module_import_add(name, 1)` and leaves the list in place. The interface writes every list (5403-5406), and the
importer's lookup restricts the re-export of M to the listed names (3375-3385).

Missing condition: a whole re-export of M in the block makes its name lists void.

## Regression lock
none

## Likely fix
When writing the interface (or at the plain import), drop the `yasc_reexp_lists` entries of a module that the same
block also re-exports without a list.

**Fix complexity:** S
