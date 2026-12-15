# `ve_item_alias` misses `borrows(member)` aliasing across distinct base items with different inner indices

**Status:** open · **Severity:** diagnostics (missing `-Wlifetime` use-after-free error) · **Found:** 2026-12-15 (local review of `grp_lifetime__dp_loc_30`) · **Reported by:** Antigravity

## Summary

When two `borrows(member)` items are reached through aliasing pointers (`c->ibase[i] != c->ibase[j]` where `ve_base_alias` returns 1, e.g. `h->in[i]` and `h->in[0]`), `ve_item_alias` requires `c->istart[i] == c->istart[j] && c->iidx[i] == c->iidx[j]`, missing aliasing whenever the inner struct array uses a different index variable, offset, or mixed constant/variable indices (e.g. `h->in[i]->arr[k].buf` freed vs `h->in[0]->arr[0].v` read).

## Reproducer

Tested with `./libs/tinycc/armv8m-tcc -Wlifetime -c`:

```c
#pragma yasc
void my_free(drop char *?owned ptr);
struct Sub { char *?owned buf; char *?borrows(buf) v; };
struct Node { struct Sub arr[4]; };
struct Holder { struct Node *in[2]; };

char bad_read_param2(inout struct Holder *h, int i, int k);
char bad_read_param2(inout struct Holder *h, int i, int k)
{
  char c = 0;
  my_free(move(h->in[i]->arr[k].buf));
  if (h->in[0]->arr[0].v)
    c = *h->in[0]->arr[0].v; // expected: use-after-free error; actual: no error (rc=0)
  h->in[i]->arr[k].v = nullptr;
  return c;
}
```

Replacing `h->in[i]` with `h->in[0]` (same `ibase`) triggers `error: 'v' may be used after 'buf', which it borrows from, was freed or changed`.

## Root cause

`source/ir/lifetime.c:9354-9362` (`ve_item_alias`):

When `c->ibase[i] != c->ibase[j]`, line 9359 gates aliasing on strict equality `c->istart[i] == c->istart[j] && c->iidx[i] == c->iidx[j]` before calling `ve_base_alias`, instead of applying the same inner-index alias logic used in the `c->ibase[i] == c->ibase[j]` branch (`L9360-9361`).

## Regression lock

none.

## Likely fix

In `ve_item_alias`, when `c->ibase[i] != c->ibase[j]` and `ve_base_alias(c, c->ibase[i], c->ibase[j], 0)` is true, allow aliasing either when `istart`/`iidx` match or when the inner index rule (`(c->iidx[i] != -1 || c->iidx[j] != -1)` without disjoint constant element starts at the same `iidx`) holds.

**Fix complexity:** S
