# -Wlifetime: a view stored into `tab[i]`, `gp->name` or `s->next->name` is not reported

**Status:** open · **Severity:** correctness (missing diagnostic) · **Found:** 2026-12-13 (Sonnet review of `tcc_ir_view_escape_check`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A store counts as leaving the function only when its destination is the global symbol itself (`g = p`, `tab[1] = p`) or
an address made directly from a parameter (`s->name = p`). A computed element of a global array, and any pointer that was
itself read from a global or from a parameter's object, are lasting destinations too, and a view stored there is silent.
dp-store-through-indexed-global-or-copy-missed.md is the same shape in another check (-Wdangling-pointer, `dp_block`).

## Reproducer
`out/v/dest.c`, `tcc -Wlifetime -c` (judge `o0`; `out/r/globdest.c`, `out/r/deepdest.c` are its halves):
```c
// diag: -Wlifetime
#pragma yasc
struct S
{
  const char *?name;
  struct S *?next;
};
const char *?tab[4];
struct S *?gp;
void ctl(inout struct S *s, char *p);
void ctl(inout struct S *s, char *p)
{
  tab[1] = p; // expect-error: 'p' is a view
  s->name = p; // expect-error: 'p' is a view
}
void elem(char *p, int i);
void elem(char *p, int i)
{
  tab[i & 3] = p; // expect-error: 'p' is a view
}
void thru(char *p);
void thru(char *p)
{
  if (gp)
    gp->name = p; // expect-error: 'p' is a view
}
void deep(inout struct S *s, char *p);
void deep(inout struct S *s, char *p)
{
  s->name = nullptr;
  if (s->next)
    s->next->name = p; // expect-error: 'p' is a view
}
int main(void)
{
  return 0;
}
```
| line | 13 `tab[1]` | 14 `s->name` | 19 `tab[i & 3]` | 25 `gp->name` | 32 `s->next->name` |
|---|---|---|---|---|---|
| expected | error | error | error | error | error |
| tcc -O0, -O1, -O2, -Os | error | error | **nothing** | **nothing** | **nothing** |

## Root cause
Pass: none (the IR lifetime check). source/ir/lifetime.c, `ve_block`, the store tests at lines 10251-10256 (and
10230-10235, the same for views of owned variables), read from the source: the destination is lasting if its tag is
`IROP_TAG_SYMREF` or `ve_vreg(dv) & VE_PARAM`.
- `tab + i` and a pointer loaded from `gp` are temps with neither mark.
- a pointer loaded through a parameter gets `ve_vreg(..) & VE_SRC` (line 10302), which drops `VE_PARAM` (bit 63).

Missing condition: every address derived from a global, and every pointer loaded from a global's or a parameter's object,
points at storage that outlives the function.

## Regression lock
none

## Likely fix
A "lasting" bit that an address computed from a SYMREF, a load from a global and a load through a lasting pointer all
carry, tested at both stores in place of the tag / `VE_PARAM` test. Keep the "same object" exemption (`m = v1 & ~dm`,
`s->peek = s->buf`).

**Fix complexity:** M
