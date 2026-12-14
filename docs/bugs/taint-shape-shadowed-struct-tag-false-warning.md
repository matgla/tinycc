# -Wtainted-format: a block-scope `struct S` and the file-scope `struct S` give one call shape (ts_type names a struct by its tag): false warning

**Status:** open · **Severity:** correctness (false diagnostic) · **Found:** 2026-12-11 (Sonnet review of `ts_type`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A call through a function pointer is taken to reach every address-taken function of the same "shape", the string
`tcc_typesig_type` writes for the function type. `ts_type` writes a struct as `struct ` + its tag, so a block-scope
`struct S { char c; }` that shadows the file-scope `struct S { int a; }` gives the same string. A pointer typed with
the inner struct is then joined with a function typed with the outer one, and -Wtainted-format warns about a
`printf(s)` that no call with untrusted data can reach.

## Reproducer
out/tag_shadow.c (`// diag: -Wtainted-format`, no expect comment: no warning is correct):
```c
// diag: -Wtainted-format
#include <stdio.h>
struct S { int a; };
__attribute__((noinline)) static void say(const char *s, struct S *p) { printf(s); }
__attribute__((noinline)) static void quiet(const char *s, struct S *p) { printf("%s", s); }
__attribute__((noinline)) int run(int argc, char **argv)
{
  void (*keep)(const char *, struct S *) = argc > 100 ? say : quiet;
  struct S s1 = {0};
  keep("x", &s1);
  {
    struct S { char c; };
    struct S s2 = {0};
    void (*fp)(const char *, struct S *) = 0;
    if (argc > 200)
      fp = (void (*)(const char *, struct S *))0;
    if (fp)
      fp(argv[1], &s2);
  }
  return 0;
}
int main(int argc, char **argv) { return argc > 5 ? run(argc, argv) : 0; }
```

| | diagnostics |
|---|---|
| expected (the program's comments) | none |
| tcc -O0 (judge `o0`) | `4: warning: the format of 'printf' comes from untrusted input: write printf("%s", ...)` |

`fp`'s type `void (*)(const char *, struct S *)` names the inner struct: `say` cannot be assigned to it without a cast.

## Root cause
Pass: none (-Wtainted-format, source/ir/taint.c).
- source/frontend/gen/decl/typesig.c:153-163 (`ts_type`, VT_STRUCT): `pstrcat(buf, ..., get_tok_str(v, NULL))`, the
  tag only, for any named struct.
- source/ir/taint.c:470-480 `taint_shape` interns that string; taint.c:1598-1601 joins a call through a pointer with
  every taken function whose shape `shape_match`es (equal strings).
Missing condition: two different struct types get different shapes (a shadowing tag must not print like the outer
one).

## Regression lock
none

## Likely fix
Have `taint_shape` key a struct by its Sym (or let `ts_type` add a scope/definition index when the tag's Sym is not
the file-scope one); -Wcross-tu needs the plain tag across units, so keep that spelling for it.

**Fix complexity:** M
