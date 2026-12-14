# A parameter `int (*)[n]` (VLA bound) and `int (*)[3]` make two function types "incompatible": false warning, refused redeclaration

**Status:** open · **Severity:** correctness (false diagnostic; rejects valid program) · **Found:** 2026-12-11 (Sonnet review of `ts_type`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
C 6.7.6.2p6 makes `int (*)[n]` and `int (*)[3]` compatible, and so the function types `void(int, int (*)[n])` and
`void(int, int (*)[3])`. tcc treats them as different: assigning such a function to a pointer of the other type warns
"assignment from incompatible pointer type", and redeclaring the function with the fixed bound is a hard error
"incompatible types for redefinition". Two VLA bounds (`[n]` against `[m]`) or two fixed bounds are fine.

## Reproducer
Judged: out/vla_n.c (`// diag: -Wtainted-format`, verdict `o0`): tcc -O0 gives `7: warning: assignment from incompatible
pointer type` for `void (*fp)(const char *, int, int (*)[3]) = say;` with `say(const char *s, int n, int (*a)[n])`.
Reduced (verifier, `armv8m-tcc -ccompat -c`):
```c
void say(int n, int (*a)[n]) { (void)a; }
void say2(int n, int a[][n]) { (void)a; }
void (*fp)(int, int (*)[3]) = say;    /* line 3 */
void (*fp2)(int, int (*)[3]) = say2;  /* line 4 */
int main(void) { return 0; }
```

| | output |
|---|---|
| gcc -m32 -Wall -Wextra, clang -m32 -Wall -Wextra | no diagnostic |
| tcc (every level: front end) | `3: warning: assignment from incompatible pointer type`, the same at line 4 |

Redeclaration:
```c
void say(int n, int (*a)[n]);
void say(int n, int (*a)[3]);
```
gcc and clang accept it (gcc -Wall only notes -Wvla-parameter); tcc: `2: error: incompatible types for redefinition of
'say'`.

## Root cause
Pass: none (front end).
- source/frontend/gen/type/compare.c:542 `compare_types`, reached from `is_compatible_func` (compare.c:365) for each
  parameter (and through the pointer to the pointed-to array): `t1 = type1->t & TYPE_ID(type1->t)` keeps the array
  kind bits. A VLA type is `VT_PTR | VT_VLA` without VT_ARRAY (tcc.h:3233; declarator.c builds it so, see
  auto-vla-array-and-pointer-to-vla.md), a sized array `VT_PTR | VT_ARRAY`, so `if (t1 != t2) return 0;` fails before
  the dimension test that already accepts an unknown size (`type1->ref->c < 0 || ...`). The two callers that report
  it: assign_check.c:1201 (warning) and attr_merge.c:420-428 (error). (The VT_VLA / VT_ARRAY bits as the difference
  are read from the source, not traced; the behaviour matches it: `[n]` against `[m]` passes.)
Missing condition: array types that differ only in one being variably modified are compatible (when the element
types are).

## Regression lock
none

## Likely fix
In `compare_types`, when one side is a VLA and the other a sized or unsized array (or VLA), compare the element
types only (treat the VLA's size as unknown), instead of failing on `t1 != t2`.

**Fix complexity:** S
