# -Wlifetime: a `?:` of two valid pointers stored into a `borrows(member)` member is rejected

**Status:** open · **Severity:** false diagnostic (a correct program is rejected with an error) · **Found:** 2026-12-09 (Sonnet review of `ve_field_ok`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`c->key = x ? c->buf : c->buf + 1;` stores only pointers into `c->buf`, yet the check says
"'key' borrows from 'buf': it can hold only a pointer into the same object's 'buf'".
Same for `c->label = x ? c->name : "ab";` (array member or static storage, both allowed by `borrows(name, static)`),
and for a local initialised from such a `?:` and then stored (`char *view k = x ? c->buf : c->buf + 1; c->key = k;`).
Each arm alone is accepted (`c->key = c->buf + x;`, `c->label = c->name + x;` in out/d.c, no diagnostic).

## Reproducer
out/c.c (judge verdict `o0`):
```c
#pragma yasc
// diag: -Wlifetime
struct cache { char *owned buf; int n; char *borrows(buf) key; char name[8];
               const char *borrows(name, static) label; };
void f2(inout struct cache *c, int x);
void f2(inout struct cache *c, int x)
{
  c->key = x ? c->buf : c->buf + 1;
}
void f4(inout struct cache *c, int x);
void f4(inout struct cache *c, int x)
{
  char *view k = x ? c->buf : c->buf + 1;
  c->key = k;
}
```
| | diagnostics |
|---|---|
| expected | none on lines 8 and 14 |
| tcc -O0, -O1, -O2, -Os -Wlifetime | `8: error: 'key' borrows from 'buf': ...`, `14: error: 'key' borrows from 'buf': ...` |

out/d.c line 8 (`c->label = x ? c->name : "ab";`): `8: error: 'label' borrows from 'name': ...` at every level
(judge `o0`). out/a.c line 12 is the same `?:` as c.c line 8.

## Root cause
Pass: none (IR lifetime check). source/ir/lifetime.c, `ve_field_ok` line 9691. The `?:` result is one TEMP defined in
both arms (-O0 IR of f2: `0007: T4 <-- T3***DEREF*** ADD #1` and `0009: T4 <-- T2***DEREF*** [LOAD]`, then
`0010: T1***DEREF*** <-- T4 [STORE]` in the join block). `ve_block` bumps `c->gen` at the start of every block
(line 10001), and the per-temp origins (`tab/tao/tlb/tlo`) are valid only while `c->tgen[pos] == c->gen`; the arms'
definitions are in other blocks than the STORE, so at the store `tgen[pos] != gen` and line 9691 returns 0 ("not
into the member"). Missing condition: a temp whose origin is not known at the store (stale generation, a
`tmulti` temp) is not known to point elsewhere; it must be treated as unknown (VE_BASE_LENIENT) or as the join of its
definitions.
The local form (f4) goes the same way: the copy `V0 <-- T2 [ASSIGN]` in the join block finds T2 stale, so
`ve_addr` records the temp's own vreg as `V0`'s base, which never equals the destination object (inference, read
from the source; no patched build).

## Regression lock
none

## Likely fix
In `ve_field_ok` (and in the ASSIGN/LOAD copy path that records a local's origin), treat a TEMP with
`c->tgen[pos] != c->gen` (or `c->tmulti[pos]`) as unknown: `lb = ab = VE_BASE_LENIENT`, accepted like a local of
unknown origin; or keep per-definition origins of multi-definition temps and require every one to pass.

**Fix complexity:** S
