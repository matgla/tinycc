# `#line N "name"`: escape sequences in the file name are kept, so `__FILE__` differs from GCC

**Status:** open · **Severity:** correctness (wrong string constant, every level) · **Found:** 2026-12-07 (Sonnet review of `macro_subst_tok_1`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The file name of a `#line` directive (and of a `# N "file"` line marker) is a string literal: GCC and clang process
its escape sequences, so `#line 100 "d\\n.c"` names the file `d\n.c` (5 characters, one backslash). tcc takes the
raw spelling between the quotes, so the name keeps both backslashes, and `__FILE__` (which re-escapes the name)
then gives a string with two. Separately, tcc prepends the directory of the real source file to a relative
`#line` name (upstream tcc behaviour, `tccpp_putfile`); GCC uses the name as written. Only the escape handling is
claimed as the bug here.

## Reproducer
```c
#include <stdio.h>
#include <string.h>
int main(void)
{
#line 100 "d\\n.c"
  const char *f = __FILE__, *b = strrchr(f, '/');
  b = b ? b + 1 : f;
  printf("%d %s\n", (int)strlen(b), b);
  return 0;
}
```

| | output |
|---|---|
| gcc, clang | `5 d\n.c` |
| tcc -O0, -O1 | `6 d\\n.c` |

Run on QEMU (mps2-an505, `tcc_run`); the program strips the directory tcc prepends. The pack's `out/e.c` (judge
verdict `o0`) shows both differences (`#__FILE__` and `__FILE__`, length 70/68 against 8/5).

## Root cause
Pass: none (preprocessor).
- source/frontend/tccpp.c:5444-5447: for a `TOK_PPSTR` the raw text is used after cutting the quotes
  (`tokc.str.data[size - 2] = 0; tccpp_putfile(tokc.str.data + 1)`), with no escape processing.
- tccpp.c:5232-5247 (`tccpp_putfile`) prepends `file->true_filename`'s directory to a relative name.
Missing condition: the `#line` / line-marker file name must be unescaped as a string literal (as `parse_string`
does for ordinary literals) before it becomes the file name.

## Regression lock
none

## Likely fix
Run the escape decoding used for string literals on the PPSTR before `tccpp_putfile`.

**Fix complexity:** S
