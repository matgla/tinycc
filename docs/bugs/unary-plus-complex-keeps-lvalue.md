# Unary `+` on a `_Complex` operand keeps the lvalue

**Status:** open · **Severity:** accepts invalid · **Found:** 2026-12-23
**Reported by:** Claude Sonnet 5.6
**Fix complexity:** S

## Summary

`+z` of a `_Complex` lvalue leaves the lvalue and its qualifiers on the value
stack, so `+z = w;` and `&(+z)` compile. The scalar floating case is fixed.

## Root cause

`source/frontend/gen/expr/unary.c`, `case '+':` skips the complex types: a plain
`gv()` loads only one part of a complex pair, and `0 + z` would turn `-0.0` into
`+0.0`.

## Reproducer

```c
void f(double _Complex z) { +z = 1.0; }   /* gcc: lvalue required */
```

## Regression lock

None.
