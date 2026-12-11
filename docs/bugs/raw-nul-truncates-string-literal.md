# A raw NUL byte inside a string literal cuts the literal short

**Status:** open · **Severity:** correctness (wrong data; only with a raw 0x00 byte in the source) · **Found:** 2026-12-08 (Sonnet review of `parse_escape_string`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A string literal that holds an actual 0x00 byte (not the `\0` escape) ends at that byte: the rest is dropped and
`sizeof` is smaller. GCC and clang keep the byte and what follows it (with a warning).

## Reproducer
`out/nul.c`. `<NUL>` stands for one raw 0x00 byte in the file:

```c
#include <stdio.h>
__attribute__((noinline)) static void show(const char *p, int n){ int i; for(i=0;i<n;i++) printf("%d ", (unsigned char)p[i]); printf("\n"); }
int main(void){
  static const char a[] = "a<NUL>b";
  printf("%d\n", (int)sizeof a);
  show(a, sizeof a);
  printf("%d\n", (int)sizeof("xy<NUL>zw"));
  return 0;
}
```

| | output |
|---|---|
| clang (ASan, UBSan), clang -O2, gcc -O2 | `4` / `97 0 98 0` / `6` |
| tcc -O0, -O1, -O2 | `2` / `97 0` / `3` |

Judge verdict `o0`; -O1 and -O2 run with `tcc_run`. A raw NUL in the source is outside the basic source character set
(implementation-defined), but tcc neither keeps it nor diagnoses it: it silently drops the rest of the literal.

## Root cause
Pass: none (preprocessor).
source/frontend/tccpp.c:5528 (`parse_escape_string`) treats any zero byte as the end of the input, although
`parse_string` (tccpp.c:5753-5768) knows the length and copies all `len` bytes.

Missing condition: the loop must end at the literal's length, not at the first zero byte.

## Regression lock
none

## Likely fix
Pass `len` to `parse_escape_string` and loop while `p < buf + len` (keep the 0 sentinel for the look-ahead).
By reading only, not run: a character constant holding a raw NUL has the same cause.

**Fix complexity:** S
