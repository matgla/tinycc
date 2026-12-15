# `tg_item_at` matches tagged-union owned members by byte offset alone, misattributing same-offset variants

**Status:** open · **Severity:** diagnostics (missing dangling/leak errors and false-positive ownership errors under `-Wlifetime`) · **Found:** 2026-12-15 (local review of `grp_lifetime__sc_join_30`) · **Reported by:** Antigravity

## Summary

When a `union(tag)` contains two or more variants with owned pointers/handles sharing the same union offset (e.g. `char *?owned s when(K_STR);` and `char *?owned b when(K_BUF);`), `tg_item_at` matches accessed fields purely by byte offset and always returns the first item (`j = 0`). Operations on `u.b` (`j = 1`) are attributed to `u.s` (`j = 0`), causing missed dangling-return and overwrite-leak errors as well as false-positive ownership errors when freeing `u.b` and changing `kind`.

## Reproducer

Tested with `./libs/tinycc/armv8m-tcc -Wlifetime -c`:

```c
#pragma yasc
void my_free(drop char *?owned ptr);
char *?owned(my_free) my_alloc(void);

enum Kind { K_NONE, K_STR, K_BUF };
struct Val {
  int kind;
  union(kind) {
    int dummy when(K_NONE);
    char *?owned s when(K_STR);
    char *?owned b when(K_BUF);
  } u;
};

void bad_free_second_variant(struct Val *v);
void leak_overwrite_second(inout struct Val *v);
void false_pos_null_second(inout struct Val *v);

void bad_free_second_variant(struct Val *v)
{
  if (v->kind == K_BUF) {
    my_free(move(v->u.b));
    return; /* expected: error (u.b freed while kind selects it); actual: no error */
  }
}

void leak_overwrite_second(inout struct Val *v)
{
  if (v->kind == K_BUF) {
    my_free(move(v->u.b));
    v->u.b = my_alloc();
    v->u.b = my_alloc(); /* expected: leak error; actual: no error */
  }
}

void false_pos_null_second(inout struct Val *v)
{
  if (v->kind == K_BUF) {
    my_free(move(v->u.b));
    v->u.b = nullptr;
    v->kind = K_NONE; /* expected: no error; actual: false error 'u.b' may still own memory */
  }
}
```

## Root cause

`source/ir/lifetime.c:13205-13217` (`tg_item_at`):

`tg_item_at` loops `for (int j = 0; j < y->nown; j++)` and returns the first `j` matching `t->keys[x].off - y->tag_rel + y->own_off[j] == k->off`. When multiple union variants place owned pointers at the same offset inside the union, every access to `j > 0` matches `j = 0`.

## Regression lock

none.

## Likely fix

Filter candidate `j` values in `tg_item_at` by either the active tag state (`y->own_mask[j] & active_tag_mask`) passed from the caller (`tg_step`) or by the `IRTagNote` variant/member identity recorded by the frontend, falling back to offset match only when multiple variants cannot be disambiguated.

**Fix complexity:** M
