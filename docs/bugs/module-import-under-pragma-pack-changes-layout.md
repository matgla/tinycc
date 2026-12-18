# The importer's `#pragma pack` re-lays out an imported module's structs: member offsets differ from the module's

**Status:** open · **Severity:** correctness (miscompile: ABI mismatch between importer and module) · **Found:** 2026-12-14 (Sonnet review of `yasc_import`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`import m;` while `#pragma pack` is in effect parses m's interface under the importer's pack state. An exported struct
gets other member offsets than in m's own compile, so the two objects disagree about the ABI. Nothing is diagnosed.
docs/yasc/modules.md already refuses `export` under `#pragma pack` because "the importer would need the same pack
state"; the importer's side has no such guard.

The judge cannot run it: an own module needs a second file, and in the judge a libc `import` under pack failed with a
float-ABI mismatch of the judge's module directory (followed by a false "out of pack stack":
recover-file-scope-error-resets-pack-stack.md). Verified with armv8m-tcc only (no verdict); reproduced by the verifier.

## Reproducer
Files in `out/r2/`.

```c
// m.yc
#pragma yasc
module m;
export public
{
  struct S
  {
    char c;
    int v;
  };
  constexpr int ssize = sizeof(struct S);
}
// u.c
#pragma yasc
module u;
#pragma pack(push, 1)
import m *;
#pragma pack(pop)
_Static_assert(sizeof(struct S) == ssize, "importer and module lay struct S out differently");
// w.c
#pragma yasc
module w;
#pragma pack(push, 1)
import m *;
#pragma pack(pop)
export public { void put(inout struct S *p); }
void put(inout struct S *p) { p->v = 1234; }
```

```
armv8m-tcc -ccompat -c m.yc -o m.o
armv8m-tcc -ccompat -I. -c u.c -o u.o
armv8m-tcc -ccompat -I. -O1 -c w.c -o w.o
```

| unit | result |
|---|---|
| `u.c`, -O0, -O1, -O2, -Os | `u.c:6: error: importer and module lay struct S out differently` |
| `v.c` (u.c without the pragmas) | compiles |
| `w.c`, -O1 | `str.w r1, [r0, #1]` |
| `y.c` (w.c without the pragmas), -O1 | `str r1, [r0, #4]` |

The same with libc modules (compiled with `-fmodule-src=libs/libc -I libs/libc/include`): `sizeof(struct utmpx)` is 84,
82 after `import utmpx *;` under `pack(1)`; `sizeof(siginfo_t)` is 32, 30 after `import signal *;` (re-checked by the
verifier with both imports in one unit).

## Root cause
Pass: none (front end). `source/frontend/gen/decl/module.c:yasc_import`, lines 8099-8112: the interface is parsed
(`decl()`, 8109 headers and 8112 tokens) with `s1->pack_stack` as the importer left it. The function saves `tok` and
`tokc` but not the pack state. The interface's own `TOK_PACK_REPLAY` tokens only carry pragmas written inside a
declaration; everything else relies on the default state, which the writer guarantees (`yasc_export_capture`, 3843).

Missing condition: an interface's tokens are parsed under the default pack state, whatever the importer has in effect,
and the importer's state is restored afterwards.

The c_header blocks and the `#include`d headers sit before `__yasc_import_end`; whether they should follow the
importer's state as a C header does is a separate choice (an exported struct that names one of their types needs the
default too).

## Regression lock
None.

## Likely fix
Around `begin_macro(body, 1) ... end_macro()` save the pack stack, install the default (`pp_pack_enter(s1, saved, NULL)`
/ `pp_pack_leave`, tccpp.c) and restore it. The same around `yasc_replay_c_header` if c_header text is included.

**Fix complexity:** S
