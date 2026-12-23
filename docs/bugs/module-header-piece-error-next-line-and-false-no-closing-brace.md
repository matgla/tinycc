# An -fmodule-header error in an exported piece points at the next declaration; in the block's last piece a false "the export block has no closing '}'" follows

**Status:** closed (fixed 2026-12-24: `yasc_export_piece` tracks `piece_line` from `TOK_LINENUM` and reports `defer`/method-call `-fmodule-header` errors via `tcc_error_noabort` at `piece_line`, avoiding the false unclosed-block error) · **Severity:** diagnostics (wrong line, a false error after a real one; no wrong code) · **Found:** 2026-12-10 (rework of the review of `yasc_method_name_known`) · **Reported by:** claude-opus-5-5 (program, verification)

## Summary
The C-header writer (`-fmodule-header`, source/frontend/gen/decl/module.c `yasc_export_piece`) checks an exported
piece only when the next file-scope declaration starts (`yasc_file_scope_decl` -> `yasc_export_finish`). Its errors
("an exported static inline function calls the method 'len2'", "... uses 'defer', which C does not have") are raised
with the current token there, so they name the line of the token after the piece, not the piece. When the piece is
the last one of the `export public { ... }` block, that token is the block's `}`; the error's recovery goes on past
it, the block is never closed, and at the end of the file a second, false error says "the export block has no
closing '}'" (on the block's opening line). When another declaration follows inside the block, recovery skips that
declaration instead (it is no longer exported: a later definition of it gets "'other' defined but not used").

## Reproducer
```c
// diag: -Wno-unused
#pragma yasc
#pragma comment(option, "-fmodule-dir=/tmp/rw00m7 -fmodule-header=/tmp/rw00m7")
module p7;
export public {
  struct vec
  {
    int x, y;
    int len2(struct vec *self) { return self->x * self->x + self->y * self->y; }
  };
  static inline int twice(struct vec *p) { return p->len2() * 2; } // expect-error: calls the method 'len2'
}
```
(out/p7.c; the module dir is under the judge sandbox's private /tmp.)

| | diagnostics |
|---|---|
| wanted (the program's expect comment) | `11: error: ... calls the method 'len2'` |
| tcc -O0 (judge `o0`) | `12: error: -fmodule-header: an exported static inline function calls the method 'len2': ...` and `5: error: the export block has no closing '}'` |
| tcc -O1 / -O2 / -Os | same as -O0 (front end) |

Same with `defer` in the exported inline body (the other check at module.c:4824-4826): the error on the `}` line and
the false "no closing '}'". With a further piece `int other(int a);` after `twice` inside the block, the error names
the `other` line and `other`'s definition below the block warns "'other' defined but not used" (tcc run by hand,
armv8m-tcc -O0).

## Root cause
Pass: none (front end, module.c).
- source/frontend/gen/decl/module.c:796-797: `if (yasc_pending) yasc_export_finish();` runs at the start of the next
  declaration, before the `}` test at 816-818 that closes the block (`yasc_export_block = 0`).
- module.c:4824-4831 (`yasc_export_piece`): `tcc_error(...)` with `file->line_num` of the current token (the `}` or
  the next piece), not of the piece's tokens.
- The error recovery (libtcc.c `error_longjmp` -> `tcc_recover_jump`) resumes after the current declaration, so the
  `}` (or the next piece) is consumed without going through module.c:816-818; then at EOF module.c:875-879 reports the
  open block. Inference from the output: the recovery point was not traced.

Missing condition: a piece's C-header error is reported at the piece's own line and does not leave the export block
open (or, at the `}`, does not consume it).

## Regression lock
none

## Likely fix
Record the piece's first line when it is captured (`yasc_export_capture`) and set `file->line_num` to it around the
checks in `yasc_export_piece`; make those errors `tcc_error_noabort` (the piece is dropped from the header, the parse
goes on at the token it stands on), as module.c:6401 already does for the name-list check.

**Fix complexity:** S
