# -Wformat accepts any pointer for `%ls`, `%S` (printf) and `%ls`, `%lc`, `%C`, `%S` (scanf)

**Status:** open · **Severity:** correctness (missing diagnostic) · **Found:** 2026-12-11 (Sonnet review of `fmt_directive`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
fmt_type_ok uses `is_ptr` for wide string conversions (l.1096-1097, l.1118-1119), so `myp("%ls", char_ptr)`,
`myp("%ls", double_ptr)`, `myp("%S", int_ptr)`, `mys("%ls", char_ptr)`, `mys("%lc", int_ptr)`, `mys("%lc", double_ptr)` pass.
gcc requires `wchar_t *`.

## Reproducer
out/a3.c (`// diag: -Wformat`, `myp` printf, `mys` scanf, `wchar_t` = unsigned int, 4 bytes):
lines 12, 13, 14, 18, 20, 22 get a gcc warning ("format '%ls' expects argument of type 'wchar_t *', but argument 2 has
type 'char *'"); tcc -O0..-Os warns only on line 17 (`%lc` with a double). Judge verdict `o0`. The correct `%ls` with
`wchar_t *` and `%lc` with `wint_t` are silent on both sides.

## Root cause
Pass: none (front end, -Wformat). attr_checks.c fmt_type_ok l.1096-1097 and l.1118-1119: `return is_ptr;` (also accepts function types). The pointee
is never compared with wchar_t.

Missing condition: the argument of a wide string conversion must be a pointer to wchar_t (a pointer to wint_t/wchar_t for scanf `%lc`), not any pointer.

## Regression lock
none.

## Likely fix
Compare `pt` with the target's wchar_t (4 bytes unsigned on ARM newlib) by size and signedness class.

**Fix complexity:** S
