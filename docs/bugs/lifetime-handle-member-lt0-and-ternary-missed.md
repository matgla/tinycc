# `lt_handle_null` drops invalid (`LT_N_NULL`) state for narrowed handle members (`p->fd < 0`) and ternary handle constants

**Status:** open · **Severity:** diagnostics (missing `-Wlifetime` invalid-handle error) · **Found:** 2026-12-15 (local review of `grp_lifetime__lt_handle_30`) · **Reported by:** Antigravity

## Summary

`lt_handle_null` treats any non-vreg operand whose `lt_value_null(c, op)` result is not exact `LT_N_NULL | LT_N_SET` as `LT_N_SET` (valid). Consequently:
1. A handle member read directly as a memory lvalue (`p->fd`) that has been narrowed to invalid (`if (p->fd < 0) use_fd(p->fd);`) evaluates to `LT_N_NULL` via `lt_deref_path`, fails `== (LT_N_NULL | LT_N_SET)`, and is silently treated as valid.
2. A temporary holding a conditional of integer constants (`use_fd(c ? -1 : 1)`) falls through to `lt_value_null` (which tests `== 0` for pointers rather than `< 0` for handles) and is silently accepted as valid.

## Reproducer

Tested with `./libs/tinycc/armv8m-tcc -O0 -Wlifetime -c` and `-O1 -Wlifetime -c`:

```c
#pragma yasc
void close_opt(int drop ?owned(close_opt) fd);
void use_fd(int view fd);

struct Box {
  int ?owned(close_opt) fd;
};

void test_ptr_lt0(struct Box *p);
void test_ternary_neg1_pos1(int c);

void test_ptr_lt0(struct Box *p)
{
  if (p->fd < 0)
    use_fd(p->fd); /* expected: error (invalid handle); actual: no error */
}

void test_ternary_neg1_pos1(int c)
{
  use_fd(c ? -1 : 1); /* expected: error (handle may be invalid); actual: no error */
}
```

Control cases `int fd = -1; use_fd(fd);` and `if (fd < 0) use_fd(fd);` report `error: an invalid handle is passed as argument 1 of 'use_fd', which is not '?'`.

## Root cause

`source/ir/lifetime.c:2982-2994` (`lt_handle_null`):

At line 2993:
```c
return lt_value_null(c, op) == (LT_N_NULL | LT_N_SET) ? LT_N_NULL | LT_N_SET : LT_N_SET;
```
When `lt_read_var(c, op) < 0` (true for `p->fd` `is_lval` memory operands and ternary temps), `lt_value_null` can return `LT_N_NULL` (when narrowed by `if (p->fd < 0)`), yet the strict `== (LT_N_NULL | LT_N_SET)` comparison maps `LT_N_NULL` to `LT_N_SET`. Meanwhile `lt_value_null` only checks pointer nullness (`== 0`), not handle invalidity (`< 0`), on constant expressions.

## Regression lock

none.

## Likely fix

Preserve `LT_N_NULL` in `lt_handle_null` whenever `(nullbits & LT_N_NULL) != 0` (returning `nullbits ? nullbits : LT_N_SET`, i.e. distinguishing `LT_N_NULL` vs `LT_N_NULL | LT_N_SET`), and evaluate integer `< 0` rather than `== 0` when `lt_value_null` / handle-null tracking inspects immediate/ternary sources for a handle destination.

**Fix complexity:** S
