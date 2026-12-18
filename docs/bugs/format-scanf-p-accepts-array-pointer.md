# `-Wformat` accepts pointer-to-array (`int (*)[4]`) for `scanf("%p", ...)`

**Status:** open · **Severity:** correctness (missing diagnostic) · **Found:** 2026-12-16 (review of `fmt_type_ok`) · **Reported by:** Antigravity, 2026-12-16

## Summary
`fmt_type_ok` accepts `int (*)[4]` (a pointer to an array) for `scanf("%p", ...)` without warning, because array types in TinyCC carry `VT_PTR | VT_ARRAY`.

## Reproducer
`out/fmt_type_ok_scanf_p_array.c` (`// diag: -Wformat`):
```c
// diag: -Wformat
int mys(const char *fmt, ...) __attribute__((format(scanf, 1, 2)));

void test(int (*ap)[4])
{
    mys("%p", ap); // expect-warning: format
}
```
| compiler | line 6 |
|---|---|
| gcc -m32 -Wformat | `warning: format '%p' expects argument of type 'void **', but argument 2 has type 'int (*)[4]'` |
| clang -m32 -Wformat | `warning: format specifies type 'void **' but the argument has type 'int (*)[4]'` |
| armv8m-tcc -O0/-O1/-O2/-Os -Wformat | no warning (judge verdict: `o0`) |

## Root cause
Pass: none (front end, `-Wformat`). `source/frontend/gen/expr/attr_checks.c:fmt_type_ok` line 1122 (`case 'p': return pt && (pt->t & VT_BTYPE) == VT_PTR;`) only checks the basic type of `pt`. Because TinyCC encodes arrays as `VT_PTR | VT_ARRAY`, a pointer to an array passes `(pt->t & VT_BTYPE) == VT_PTR`.

Missing condition: `scanf` `%p` (`case 'p'` at line 1122) must reject pointees that are arrays (`!(pt->t & VT_ARRAY)`), vectors, or complex types.

## Regression lock
none

## Likely fix
Change line 1122 to `return pt && (pt->t & VT_BTYPE) == VT_PTR && !(pt->t & (VT_ARRAY | VT_VECTOR | VT_COMPLEX));`.

**Fix complexity:** S
