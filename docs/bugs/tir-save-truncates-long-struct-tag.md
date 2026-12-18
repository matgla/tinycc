# TCC_IR_SAVE truncates struct tag names at 255 characters in `tb[256]`, colliding distinct structs

**Status:** open · **Severity:** correctness (debug tool: the saved IR file does not compile) · **Found:** 2026-12-16 (group review of `source/ir/tir.c`) · **Reported by:** Antigravity, 2026-12-16

## Summary
`tir_write_decls`, `tir_emit_struct`, and `tir_write_op` format struct type names through `tir_type_str` into fixed `char tb[256]` buffers. Because `"struct "` takes 7 bytes, any struct tag longer than 248 characters is silently truncated to 248 characters. Two distinct structs sharing a 248-character prefix are emitted with the exact same truncated tag name, causing a redefinition error when the saved IR file is compiled back.

## Reproducer
`out/b_two_long_structs.c` (`// judge: tir`):
Two structs `struct sss..._one` and `struct sss..._two` with 248 `'s'` characters before `_one` / `_two`, both passed to `f`:
Saved `f.c` emits `struct sss...;` twice and `struct sss... { int a; };` followed by `struct sss... { int a; int b; };`.
- `-O0`, `-O1`, `-O2`, `-Os`: `judge` verdict `hit` (`rejected`: `f.c:11: error: struct/union/enum already defined`).

## Root cause
Pass: none (the IR writer). `source/ir/tir.c`: `tir_write_decls` (line 899), `tir_emit_struct` (line 593), and `tir_write_op` (line 448) all use `char tb[256]` with `tir_type_str` without checking for truncation (likewise `tir_emit_struct` line 622 uses `char mb[512]` for member declarations).
Missing condition: struct tag names written in forward declarations, definitions, `_Static_assert`, and `:ctype(...)` operands must not be truncated.

## Regression lock
none

## Likely fix
Print `struct %s` / `union %s` directly using `get_tok_str(s->v & ~SYM_STRUCT, NULL)` (or use a dynamic buffer in `tir_type_str` / `tir_decl_str`).

**Fix complexity:** S
