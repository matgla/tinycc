# w1c check reports an error for a register copy whose w1c field was cleared through a pointer to the local

**Status:** open · **Severity:** rejects-valid (false error; in yasc it cannot be lowered by -Wno-register-access) · **Found:** 2026-12-11 (Sonnet review of `tcc_ir_w1c_check`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The `irq w1c` bit of a local copy of a register is set to 0 through `p->b.irq = 0` with `p = &v`, so the store
`*r = v` writes 0 to irq (keeps it pending), which is correct; yet tcc says the field is written back as it was read
and refuses the program.

## Reproducer
`out/a5.c` function `f` (also `out/a1.c`, the same with a `sink(&v.raw)` call before the pointer store):
```c
#pragma yasc
// diag: -Wno-missing-prototypes
typedef unsigned uint32_t;
typedef union { uint32_t raw; struct { uint32_t en:1, irq:1 w1c, _r:6, div:8, _r2:16; } b; } ctrl_t;
static void f(inout volatile ctrl_t *r)
{
  ctrl_t v = *r;
  ctrl_t *p = &v;
  p->b.irq = 0;
  v.b.en = 1;
  *r = v;
}
int main(void) { return 0; }
```

| build | result |
|---|---|
| expected | no error (irq is written as 0) |
| tcc -O0 / -O1 / -O2 / -Os | `12: error: w1c field 'irq' is written back as it was read, which clears it: set it to 0 to keep it (1 clears it)` |
| tcc -O0 -Wno-register-access | `warning: -Wregister-access is an error in yasc and cannot be lowered`, the same error |

Judge: `o0 a5.c host (0, ''), tcc -O0 (... 12: error: w1c field 'irq' is written back as it was read ...)`; a1.c the same
at line 15. The check runs on the raw IR before any pass, so every level gives the same error.

## Root cause
Pass: none (yasc register-access check, source/ir/regaccess.c).
source/ir/regaccess.c:388-406, `ra_instr` store branch: the store of `p->b.irq = 0` goes through the VAR `p`;
`ra_frame_word` (124-154) follows only TEMP definitions, so it returns -1, and the stored value (a load through `p`,
not volatile) carries no read bits, so `if (!report || !v) return;` (398) leaves the state of `v`'s frame word as it
was: it still holds the volatile read in every bit, irq included. The later `v.b.en = 1; *r = v;` then reports irq.
Missing condition: a store through an address that is not resolved to a frame word must update (or clear) what the
locals whose address was taken are known to hold.

## Regression lock
none.

## Likely fix
In `ra_instr`, for a store whose address `ra_frame_word` cannot resolve, clear the state (`st[l] = 0`) of every kind-0
location (or of the frame words of address-taken locals); the same for a call that gets a local's address. That
keeps the check free of false errors at the cost of missing some true ones.

**Fix complexity:** S
