# A non-ASCII narrow literal concatenated after a wide one is widened byte by byte

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `decl_initializer`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
In `L"a" "é"` the narrow piece's UTF-8 bytes become separate wchar_t elements instead of one code point, so the array
has one element too many and wrong values.

## Reproducer
`out/h.c`:

```c
#include <stdio.h>
#include <stddef.h>
int main(void)
{
  wchar_t w[] = L"a" "é";
  printf("%d %d %d\n", (int)(sizeof w / sizeof w[0]), (int)w[0], (int)w[1]);
  return 0;
}
```

| | output |
|---|---|
| clang (ASan, UBSan), clang -O2, gcc -O2 | `3 97 233` |
| tcc -O0, -O1, -O2, -Os | `4 97 195` |

Judge verdict `o0`; -O1/-O2/-Os run with `tcc_run`. With escapes instead of UTF-8 text (`L"a" "\xc3\xa9"`,
`out/e.c`) tcc agrees with the hosts.

## Root cause
Pass: none (front end).
source/frontend/gen/init/alloc.c:116-124 (`decl_initializer`, string branch) widens the narrow token's
`tokc.str.data`, which already holds the encoded UTF-8 bytes, one byte per `nwchar_t` (`cstr_wccat(&initstr, np[z])`);
`len` (alloc.c:108) counts bytes as well.

Missing condition: a narrow piece of a wide string literal must be decoded as multibyte source characters (an escape
stays one element), not widened per byte.

## Regression lock
none

## Likely fix
Decode the narrow piece's source characters as UTF-8 when it joins a wide literal (keeping escape-produced bytes as
single elements), e.g. by lexing it as wide once the prefix is known; check the same concatenation in expressions
(`sizeof(L"a" "é")`).

**Fix complexity:** M
