# -Wformat says scanf `%C` expects `char *` instead of `wchar_t *`

**Status:** open · **Severity:** correctness (wrong diagnostic) · **Found:** 2026-12-14 (blind review of `fmt_expected`) · **Reported by:** Gemini 3.1 Pro (Antigravity)

## Summary
When a `format(scanf, ...)` call passes an argument of an incompatible type (for example `int` or `double`) for `%C`, `fmt_expected` formats the diagnostic as `expects argument of type 'char *'` instead of `'wchar_t *'`.

## Reproducer
```c
int scanf(const char *fmt, ...) __attribute__((format(scanf, 1, 2)));
void f(int x) {
    scanf("%C", x);
}
```
Compiled with `-Wformat` at `-O0` and `-O2` (front end, every optimization level):
- `armv8m-tcc -ccompat -Wformat -O0 -c`: `warning: format '%C' expects argument of type 'char *', but argument 2 has type 'int'`
- `armv8m-tcc -ccompat -Wformat -O2 -c`: `warning: format '%C' expects argument of type 'char *', but argument 2 has type 'int'`
- `gcc -Wformat -c`: `warning: format ‘%C’ expects argument of type ‘wchar_t *’, but argument 2 has type ‘int’ [-Wformat=]`
- `clang -Wformat -c`: `warning: format specifies type 'wchar_t *' (aka 'int *') but the argument has type 'int' [-Wformat]`

(Distinct from `format-wide-string-argument-unchecked.md`, which covers `fmt_type_ok` accepting any pointer for `%C`/`%S`/`%ls`/`%lc`; this bug triggers whenever a non-pointer reaches `fmt_expected`.)

## Root cause
Pass: none (front end, `-Wformat`). In `source/frontend/gen/expr/attr_checks.c`:
- `fmt_conv_class` (lines 602-603) maps `'C'` under `scanf` to class `'s'` (note: `printf` `%C` maps to `'c'`), and `fmt_type_ok` (line 1118) checks `lm == LM_L || fc->cur_conv == 'S' || fc->cur_conv == 'C'`.
- `fmt_expected` (line 1033) handles `case 's':` with `pstrcpy(buf, size, lm == LM_L || fc->cur_conv == 'S' ? "wchar_t *" : "char *");`, omitting `fc->cur_conv == 'C'`.

Missing condition: `case 's'` in `fmt_expected` does not check `fc->cur_conv == 'C'`.

## Regression lock
none.

## Likely fix
Include `|| fc->cur_conv == 'C'` in `fmt_expected` (`source/frontend/gen/expr/attr_checks.c:1033`), matching `fmt_type_ok:1118`.

**Fix complexity:** S
