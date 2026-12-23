# -Wlifetime: a `?:` with an arm that points elsewhere is accepted into a `borrows(member)` member

**Status:** open · **Severity:** missing diagnostic (use after free possible) · **Found:** 2026-12-23 (fixing the false error on a correct `?:`) · **Reported by:** Claude Sonnet 5.6

## Summary
The result of `c ? a : b` is a temporary set in the arms' blocks. At the store, `ve_field_ok` does not know where
it points and accepts it (`ve_joined`), so a wrong arm is not seen.

## Reproducer
```c
#pragma yasc
// diag: -Wlifetime
struct cache { char *owned buf; char *borrows(buf) key; };
void f(inout struct cache *c, inout char *other, int x);
void f(inout struct cache *c, inout char *other, int x)
{
  c->key = x ? other : c->buf;   /* expected: 'key' borrows from 'buf' ... */
}
```
`c->key = other;` alone is refused. Found by reading `source/ir/lifetime.c`.

## Root cause
`source/ir/lifetime.c`: `ve_block` keeps a temporary's origin only inside its block, so the origins the two arms
gave are not joined.

## Regression lock
none

## Likely fix
Follow multi-definition temporaries like local variables (`ve_ovar`) and keep an origin per definition: the store
is right only if every definition points into a named member.

**Fix complexity:** M
