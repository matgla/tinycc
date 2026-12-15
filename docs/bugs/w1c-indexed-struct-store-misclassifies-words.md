# w1c check misclassifies words on variable-indexed struct store `p[i] = v`

**Status:** open · **Severity:** rejects-valid + missing diagnostic (cannot be lowered by `-Wno-register-access` in yasc) · **Found:** 2026-12-15 (local review of `grp_regaccess__tcc_ir_note_w1c_14`) · **Reported by:** Antigravity

## Summary

On a multi-word register struct store `p[i] = v` with a non-constant index `i`, `ra_word` returns `0` for every word stored because `ra_addr` fails on the non-immediate `ADD` (`p + i * sizeof(*p)`). Every stored word is therefore checked against `n->wmask[0]`, causing both false negatives when the `w1c` field is at word `>= 1` and false positives when `w1c` is at word `0` (`v.status = 0` cleared, but `v.ctrl` at word 1 checked as word 0).

## Reproducer

Tested with `./libs/tinycc/armv8m-tcc -ccompat -Wno-missing-prototypes -c` on `.yc`:

```c
#pragma yasc
typedef unsigned uint32_t;

typedef struct { uint32_t ctrl; uint32_t status w1c; } pair_t;
void f1(inout volatile pair_t *p, int i)
{
  pair_t v = p[i];
  v.ctrl = 1;
  p[i] = v; // expected: error on 'status'; actual: exit 0 (no diagnostic)
}

typedef struct { uint32_t status w1c; uint32_t ctrl; } pair_rev_t;
void f2(inout volatile pair_rev_t *p, int i)
{
  pair_rev_t v = p[i];
  v.status = 0;
  p[i] = v; // expected: exit 0; actual: error: w1c field 'status' is written back as it was read
}
```

| case | `p[0] = v` (control) | `p[i] = v` (bug) |
|---|---|---|
| `f1` (`w1c` at word 1, uncleared) | `rc=1`: error on `'status'` | `rc=0` (no diagnostic) |
| `f2` (`w1c` at word 0, cleared `= 0`) | `rc=0` | `rc=1`: false error on `'status'` |

## Root cause

`source/ir/regaccess.c:273-295` (`ra_word`) and `source/ir/regaccess.c:157-191` (`ra_addr`):

- `ra_addr` only folds constant `ADD` (`q->op == TCCIR_OP_ADD && irop_is_immediate(s2)`); a scaled variable offset (`i * sizeof(*p)`) causes `ra_addr` to return `0`.
- When `ra_addr` returns `0`, `ra_word` returns `0` regardless of which word inside `[n->from, n->to)` is being stored. Subsequent words in a multi-word struct store are thus tested against word `0` (`n->wmask[0]`) instead of skipped or resolved relative to the base expression.

## Regression lock

none.

## Likely fix

Have `ra_addr` either trace through non-immediate base expressions (`ADD(base, mul_or_temp)`) structurally or track the constant byte displacement relative to the base temp defined prior to the unrolled word stores, or return `-1` ("unknown word") from `ra_word` when `ra_addr` fails so `ra_say` skips instead of aliasing later words onto word `0`.

**Fix complexity:** S
