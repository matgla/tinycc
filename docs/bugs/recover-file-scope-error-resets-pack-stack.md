# After a file-scope error inside `#pragma pack(push)`, error recovery drops the pack state: false errors follow ("out of pack stack", wrong layout)

**Status:** open · **Severity:** wrong diagnostic (false follow-on errors) · **Found:** 2026-12-14 (Sonnet review of `yasc_import`, judge programs p7.c/q2.c) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (reduction, verification)

## Summary
tcc goes on after an error at file scope (recover.c, up to 8 errors). The file-scope recovery point is armed once,
before the first declaration, and its restore puts back the pack stack saved then. Every `#pragma pack(push)` read
between that point and the error is undone: the structs after the error are laid out unpacked, and the matching
`#pragma pack(pop)` is refused with "out of pack stack". gcc reports only the real error.

Found through the judge: a yasc `import` under `#pragma pack(push, 1)` that fails (the judge's interface of
`utmpx`/`search` was built for another float ABI) is followed by `p7.c:7: error: out of pack stack` at the `pop`.

## Reproducer
```c
#pragma pack(push, 1)
int x = y;
struct S { char c; int v; };
_Static_assert(sizeof(struct S) == 5, "packed");
#pragma pack(pop)
int z;
```
`armv8m-tcc -ccompat -c r.c` (any -O):

| compiler | diagnostics |
|---|---|
| gcc -m32 -fsyntax-only | `'y' undeclared` only |
| tcc | `r.c:2: error: 'y' undeclared` / `r.c:4: error: packed` / `r.c:5: error: out of pack stack` |

The second and third errors are false: struct S is under `pack(1)` and the `pop` matches the `push`.

The same through a failed import (yasc, module m built with `-mfloat-abi=hard`, the unit with soft):
```c
#pragma yasc
module k;
#pragma pack(push, 1)
import m *;
#pragma pack(pop)
```
gives `k.c:4: error: '.../m.ymi' was built by another compiler or for another ABI ...: rebuild module 'm'` and
`k.c:5: error: out of pack stack`.

## Root cause
Pass: none (front end, error recovery). `source/frontend/gen/core/recover.c`: `recover_save` (lines 182-183) records
`pack_stack`/`pack_stack_ptr`, and the restore (lines 236-237) copies them back. `tccgen_decls_recovering` (line 1037)
arms the RECOVER_FILE point once for the whole file, so its saved pack state is the one at the start of the file.
The pack stack is preprocessor state, changed by directives the recovery does not skip; the file-scope restore already
makes the same exception for the dialect (`s1->yasc = file->yasc`, line 1047), not for the pack stack.

Missing condition: recovering at file scope keeps the pack state the directives read so far left in effect.

Inference (not run): the RECOVER_BODY point has the same shape for a `#pragma pack` inside a function body before
an error in that body.

## Regression lock
None.

## Likely fix
In the RECOVER_FILE branch of `tccgen_decls_recovering`, keep the live pack stack across `recover_restore` (save it
before, put it back after), as is done for `s1->yasc`; or skip the pack restore for RECOVER_FILE in `recover_restore`.

**Fix complexity:** S
