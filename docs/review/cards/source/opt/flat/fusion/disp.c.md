# source/opt/flat/fusion/disp.c

## `disp`

- hash: 154a8e1372
- status: draft
- report: disp-fusion-forwards-copy-into-multidef-base.md
- by: Antigravity, 2026-12-18 (updated from Claude Sonnet 5.5)
- kind: rewrites

**Says.**  `disp` (flat pass, `source/opt/flat/fusion/disp.c`) turns a `LOAD`, `STORE`, or lvalue-source `ASSIGN` whose address is a single-def
`base ± #imm` `ADD`/`SUB` into `LOAD_INDEXED`/`STORE_INDEXED [base, #imm, scale 0]`. Handles both single-use addresses (unwrapping single-use
`ASSIGN` base copies too and NOPing `ADD` immediately) and shared TEMP addresses whose every use in the function is a foldable displacement
target with `base` held across each window (NOPing `ADD` once no uses of `addr_vr` remain). Validates `ir_opt_du_is_single_def` and `ir_xform_indexed_operands_hold`.

**Needs.**
1. The access goes through memory at the vreg's value (the operand is a deref), not a register move written as LOAD/STORE/ASSIGN.
2. The address temp has one use (the access) and its definition that reaches the access is that ADD/SUB, the only one.
3. The base has, at the access, the value it had at the ADD: no redefinition of a VAR/PARAM/TEMP base between the two, no path that reaches
   the access without passing the ADD.
4. The displacement is a value: an IMM32 that is not itself a read of memory (`#8***DEREF***`), inside -255..4095.
5. The access width and extension survive: a LOAD keeps its deref's 8/16-bit width and signedness; a STORE keeps its dest deref's width;
   64-bit, double, struct and complex accesses stay out.
6. The destination of a load is a TEMP, and the base is a register value, not a local, llocal or lval.
7. The deref's volatile/alignment marks go to the new base operand.
8. Forwarding a copy `T <-- X`: `T` has one definition, the copy is in the same block as the ADD, and `X` holds the same value at the access.
9. The four new pool slots exist and nothing is changed before that is known.
10. The backend can encode the displacement for every access class the pass lets through (for example float32, whose VLDR takes ±1020).

**Checked by.**
1. 48 (ASSIGN needs `src1.is_lval`); 61-62 (a LOAD of a VAR). A LOAD or STORE of a non-lval PARAM/TEMP operand (a register move): NOTHING in
   the function; it holds because the DU never records a PARAM's STORE as a definition (`du_chains.c`, `dest_is_addr_use`) and no
   temp-to-temp `[LOAD]` before an ADD was seen.
2. Single use: 87 (`ir_opt_du_uses`, counts a STORE dest as a use). Only definition: NOTHING (78 takes the *last* definition by instruction
   number; `def_cnt` is not asked). Not reached with two definitions at 78; reached at 123, see 8.
3. 110 (`ir_xform_same_block`: no branch in the range, but jump targets are ignored). Redefinition of the base between ADD and access:
   NOTHING. Only the forwarded copy (8) made a valid program fail.
4. 106-107 for the range. Not an lval constant: NOTHING (95-101 look at the tag only). Same family as
   `deref-indexed-takes-dereferenced-constant-for-offset.md` (known); see Open.
5. 65-68 (64-bit, double, struct, complex); 116-117 (`irop_indexed_load_dest`, LOAD dest narrowed to the deref's width/sign); 168-169
   (ASSIGN). A STORE's width: NOTHING in the function (the value operand 158 is copied unchanged; the width comes from the backend).
6. 74-75; 108-109.
7. 156 and 165 (`irop_carry_access_marks`).
8. NOTHING: 123-131 test the use count of `T` only. **Broken**: report disp-fusion-forwards-copy-into-multidef-base.md.
9. 138-141: the test at 140 can never fail after `tcc_ir_pool_ensure`; the copy was NOPed at 131 before it (dead code).
10. NOTHING in the function (106-107 are the integer range).

**Tried.**
- 2 (two definitions at 78): `*(c ? p + 1 : q)`, `*(c ? q : p + 1)` (t1.c, t2.c): the join temp always ends with an ASSIGN/LOAD, so the ADD is never the last
  definition. "same".
- 3 (base changed between ADD and access): `*(p++ + 1)`, `int *q = p + 1; p = other; *q`, a do-while that stores through `q = p + 1` and changes `p`
  (p1, p2, p3, l1, l2): the temp is used twice (post-increment), the load goes through a VAR copy, or the dest is a VAR, so the pass
  refuses before the missing test matters. A valid C program cannot put a write of the base between the ADD and the access except through
  the forwarded copy.
- 4 (immediate range): byte, 16-bit, 32-bit and float accesses at +4094, +4095, +4096, +4097, -255, -256 (n2.c): "same", 85 of 111 lines ran.
- 5 (width of a STORE): `*(p + 3) = v` for signed/unsigned char and short with int, long long and float values, constants wider than the
  store (n1.c): "same", 73 lines ran.
- 6/7 (volatile, packed): two volatile reads and writes of the same `p + 1`, a packed struct with float/int/short/char members at odd
  offsets, `*(p + 1) = p` with the base as the stored value (b1.c, b2.c): "same", 76 and 93 lines ran.
- 10 (VLDR range): float32 loads and stores at 255, 256, 1023, -63, -64 elements (n2.c): "same".
- 8: broken, see the report; also nested `?:`, SUB and a 16-bit load (b3.c, hit), store (h2.c, hit).

**Open.**
- Lines 167-170 (the ASSIGN branch of the rewrite) never ran. No program was found that has `T <-- Tn***DEREF*** [ASSIGN]` before this pass
  (the lvalue ASSIGN at 46-51 is reached, but the sources were VARs). The width/sign of an ASSIGN with a converting dest is not judged.
- Absolute addresses: `*(char *)(p + *(int *)8)` loses its read of address 8 in this pass itself (IR: `P0 <-- ... ADD #8***DEREF***` becomes
  `LOAD_INDEXED #8`; unchanged with `TCC_DISABLE_PASS=gen:disp`, fixed by it). This is the missing `!is_lval` of the known
  `deref-indexed-takes-dereferenced-constant-for-offset.md`, now also in `disp`; the host cannot run such a program, so no judged "hit" and
  no separate report.
- LOAD/STORE with a non-lval PARAM or TEMP operand (register moves) are protected only by the DU's habit of not recording a PARAM STORE as a
  definition; no program tried.
- A STORE through a VAR address is not excluded (line 61 tests loads only); tcc copies a VAR to a TEMP first, so it was not reached.
- Only -O1 IR was read in detail; the -O2-only phases (inlining) can make other copy shapes, not tried.
- Whole function (27-181) was read; nothing left unreviewed.

## `tcc_ir_opt_gens_disp_ex`

- hash: ed63261ee8
- status: draft
- report: none
- by: Antigravity, 2026-12-18 (updated)
- kind: fact

**Says.**  Runs `opt_dsl_dispatch_disp_flat` across `LOAD`, `STORE`, and `ASSIGN` instructions via `OPT_FLAT_SWITCH_WALK` over a single `IROptDU`.

**Needs.**  none beyond the types

**Checked by.**  `disp.c:191-194` (trivial 4-line wrapper).

**Tried.**  none (trivial); `2/2` lines ran across tests.

**Open.**  none
