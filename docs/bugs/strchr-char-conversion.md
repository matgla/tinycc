# __tcc_strchr compares *s with the unconverted int c, so a c outside 0..255 never matches

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-09 (Sonnet review of `__tcc_strchr`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
C requires strchr to convert `c` to `char` before the search. The frontend redirects every 2-argument `strchr` /
`index` call to `__tcc_strchr` (source/frontend/gen/builtin/string.c:747-751), and `__tcc_strchr`
(lib/builtin.c:684) compares `*s == c` with `c` as a full int. A `c` above 255, or a negative one (char is unsigned
on this target, so `*s` is 0..255), never equals a byte, although its low byte does. Wrong at every level.

## Reproducer
```c
#include <stdio.h>
#include <string.h>
__attribute__((noinline)) int f1(const char *s, int c) { const char *r = strchr(s, c); return r ? (int)(r - s) : -1; }
int main(void)
{
  static const unsigned char buf[] = {'a', 0xFF, 'b', 0};
  const char *s = (const char *)buf;
  printf("%d\n", f1(s, 0x1FF));
  printf("%d\n", f1(s, 0x162));
  printf("%d\n", f1(s, 'b'));
  return 0;
}
```
| | output |
|---|---|
| hosts (gcc, clang) | `1 2 2` |
| tcc -O0 (judge `o0`) | `-1 -1 2` |
| tcc -O1 / -O2 / -Os | `-1 -1 2` |

File: out/p1.c.

## Root cause
Pass: none (runtime helper in libtcc1). lib/builtin.c: `__tcc_strchr`, line 684 `if (*s == c)`.
Missing condition: `c` is converted to `char` before the comparison. The same conversion makes `strchr(s, 256)`
return the terminator (`(char)256 == 0`); here the line-686 terminator test returns 0 instead.
`__tcc_strrchr` (line 888, `if (*s == c)`), the target of `strrchr` / `rindex`, has the same comparison (read from the
source; no program ran it).

## Regression lock
none

## Likely fix
`const char ch = (char)c;` at the top of `__tcc_strchr` and `__tcc_strrchr`, and compare `*s == ch`.

**Fix complexity:** S
