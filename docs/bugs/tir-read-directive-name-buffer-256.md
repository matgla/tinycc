# The IR-file loader cuts the symbol name of `.init` and `.written` to 255 characters

**Status:** open · **Severity:** rejects-valid (debug tool: the loader refuses what the writer wrote) · **Found:** 2026-12-11 (Sonnet review of `tir_read_directive`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`tir_read_directive` reads the object name of `.init NAME {...}` and `.written NAME` into `char nb[256]`
through `tir_ident` (a `snprintf`, which cuts). The writer writes the `.init` name whole (tir.c:856,
`get_tok_str(s->v, NULL)`). A name of 256 or more characters is cut, `tir_find_sym` finds no such symbol and makes
an untyped external of the cut name, and the loader stops with "define it with an initializer".
For `.written` the writer itself already cuts the name to 63 characters (`tir_write_written`, `char nb[64]`: the
open report `tir-save-truncates-long-symbol-names.md`), so today the reader's 255 cut matters there only for a
hand-written IR file or once the writer is fixed; then the flag would go to a helper symbol and the real object
would keep `possibly_written = 0`.

## Reproducer
`out/c1.c`: a const `int` table and a global `int` array whose names are 280 `n` plus `_tab` / `_wr`, read
by `f1` / `f2`, judged with `// judge: tir`.

| | result |
|---|---|
| hosts | `11 22 33 44 / 6 11` |
| tcc, saved IR file of `f1`, -O0 | `rejected`: `tcc_ir body: .init nnnn...nnn` (name cut at 255) |

(The operands and the `.written` line of the same file are cut at 63 by the writer, which is the open report
`tir-save-truncates-long-symbol-names.md`; the `.init` line is refused first and has its own buffer in the reader.)
Verified 2026-12-11: judge verdict `hit` for c1.c, error `f1.c:7: error: tcc_ir body: .init nnn...n` (255 `n`).

## Root cause
Pass: none (the IR loader). `source/ir/tir.c: tir_read_directive`: `char nb[256]` at 1810 (`written`) and
1816 (`init`), filled by `tir_ident` (1275, `snprintf(buf, size, ...)`, no check of the cut).
Missing condition: a name read from the file must be the whole name, or its length must be refused.

## Regression lock
none

## Likely fix
Make `tir_ident` an error when the token is longer than the buffer (`tcc_error("name too long")`) or read
into a buffer sized from `strlen(get_tok_str(...))`; same for `tir_read_anon` (1582) and the 64-byte `k`/`b`
buffers. **Fix complexity:** S
