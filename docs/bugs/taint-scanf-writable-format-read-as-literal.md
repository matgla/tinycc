# -Wtainted-format: a writable static char[] scanf format is read as its initial literal, so %s targets are missed

**Status:** open · **Severity:** correctness (missing -Wtainted-format warning, every level) · **Found:** 2026-12-09 (Sonnet review of `tf_literal`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`tf_literal` (source/ir/taint.c) takes the section bytes of any static symbol as "the string literal" a scanf format
points to. A writable `static char fmt[] = "%d"` that the program changes before the call (`fmt[1] = 's'`) is
analysed with its initial bytes, so `scan_text_args` finds no text conversion, the buffer scanf fills is not marked
tainted, and the later `printf(buf)` gets no warning.

## Reproducer
Program: out/t1.c (diagnostics mode, `// diag: -Wtainted-format`)

```c
// diag: -Wtainted-format
int printf(const char *, ...);
int scanf(const char *, ...);
static char fmt[] = "%d";
__attribute__((noinline)) int run(int c)
{
  char buf[64];
  fmt[1] = c;
  scanf(fmt, buf);
  return printf(buf); // expect-warning: untrusted
}
int main(void) { return run('s'); }
```

`armv8m-tcc -ccompat -Wtainted-format -c t1.c -o /dev/null`:

| | diagnostics on line 10 |
|---|---|
| expected (`// expect-warning`) | `the format of 'printf' comes from untrusted input` |
| tcc -O0, -O1, -O2, -Os | none |

The judge's verdict is `o0`. The same program with `static char fmt[] = "%s";` and no store warns on line 10 at -O0
("the format of 'printf' comes from untrusted input: write printf("%s", ...)"), so the check itself works; only the
writable format is misread.

## Root cause
Pass: none (the -Wtainted-format IR check, not an optimisation pass).
source/ir/taint.c:778, `tf_literal`: the only condition on the symbol is `s->type.t & VT_STATIC` (plus an ELF symbol
with data in a non-NOBITS section). Nothing requires the bytes to be immutable, so a static array in `.data` that the
function writes is taken as a literal. `scan_text_args` (line 796) trusts the result; only a NULL makes it treat every
argument from FIRST as text.

Missing condition: the format's symbol must be read-only (a string literal or a const object in a non-writable
section); otherwise `tf_literal` must return NULL.

## Regression lock
none

## Likely fix
In `tf_literal` also return NULL when `sec->sh_flags & SHF_WRITE` (string literals and const statics live in
`.rodata`), or when the symbol's type is not const-qualified.

**Fix complexity:** S
