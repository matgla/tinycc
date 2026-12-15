# w1c check misses `vcall` out-parameter read on scalar locals and un-noted 1-word struct locals

**Status:** open · **Severity:** missing diagnostic · **Found:** 2026-12-15 (local review of `grp_regaccess__tcc_ir_note_w1c_14`) · **Reported by:** Antigravity

## Summary

When a call `f(reg, &v)` receives a volatile register pointer alongside the address of local `v` (`vcall`), `ra_instr` only marks `c->lkind[l] == 0` frame-word locations with `~0u`. Scalar locals (`lkind == 1`) and struct locals with no prior tracked frame-word stores are never marked, so writing `v` back to a `w1c` field produces no error.

## Reproducer

Tested with `./libs/tinycc/armv8m-tcc -ccompat -Wno-missing-prototypes -c` on `.yc`:

```c
#pragma yasc
typedef unsigned uint32_t;
typedef union { uint32_t raw; struct { uint32_t en:1, irq:1 w1c, _r:30; } b; } ctrl_t;
struct regs { volatile uint32_t status w1c; };
void read_u32(volatile struct regs *r, out uint32_t *dst);
void read_into(volatile ctrl_t *r, out ctrl_t *dst);

void f_scalar(inout struct regs *g)
{
  uint32_t v = 0;
  read_u32(g, &v);
  g->status = v; // expected: error on 'status'; actual: exit 0
}

void f_struct(inout volatile ctrl_t *r)
{
  ctrl_t v = undefined;
  read_into(r, &v);
  *r = v; // expected: error on 'irq'; actual: exit 0
}
```

Controls replacing the indirect helper read with a direct read (`uint32_t v = g->status; g->status = v;` and `ctrl_t v = *r; *r = v;`) both fail (`rc=1`) with `error: w1c field ... is written back as it was read`.

## Root cause

`source/ir/regaccess.c:346-362` (`ra_instr`) and `source/ir/regaccess.c:434-471` (`tcc_ir_w1c_check`):

1. **Scalar locals (`f_scalar`):** An address-taken scalar local loaded via `STACKOFF` (`TAG_STACKOFF` with `vr` of `TCCIR_VREG_TYPE_VAR`) is queried by `ra_value` (`L202-206`, `L223-227`) under `lkind == 1` (`vr`), whereas `ra_instr` (`L358-360`) only sets `st[l] = ~0u` for `c->lkind[l] == 0` (frame words).
2. **1-word struct locals (`f_struct`):** `tcc_ir_w1c_check` (`L435-471`) pre-populates `lkind == 0` slots only for `d.is_lval` stores and `w1c_notes`-ranged `FUNCPARAMVAL`s, omitting `vcall` `FUNCPARAMVAL` arguments. For `ctrl_t v = undefined; read_into(r, &v); *r = v;`, `v`'s frame word has no `lkind == 0` slot in `c->loc`, so `ra_instr` (`L358-360`) updates nothing and `ra_value` (`L210-211`) returns `0`.

## Regression lock

none.

## Likely fix

During `tcc_ir_w1c_check`'s collection pass, also register frame words for `vcall` `FUNCPARAMVAL` arguments pointing into local frame objects (plus any `lkind == 1` `VAR` covering an address-taken scalar local), and in `ra_instr`'s `vcall` handler mark both the overlapping `lkind == 0` frame words and any `lkind == 1` scalar `vr` matching the passed address as `~0u`.

**Fix complexity:** S
