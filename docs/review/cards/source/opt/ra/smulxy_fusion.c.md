# source/opt/ra/smulxy_fusion.c

## `smul_nops`

- hash: b6eee5b91a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Number of pool operands the op reads or writes (dest+src1+src2, plus the 4th slot for MAC/indexed/SELECT).

**Needs.**  the types; count equals the real pool slots of every op (matches IROP_A_SLOT3 list in op_props.c and pool.c compaction)

**Checked by.**  ir/op_props.c SLOT3 ops: MLA,UMAAL,SMLAxy,SELECT,FMA/FMS/FNMS,LOAD/STORE_INDEXED = tcc_ir_op_is_mac + three listed

**Tried.**  Compared with op_props.c SLOT3 set; identical. p1/p2 ran all 6 lines.

**Open.**  none

## `smul_temp_pos`

- hash: 7d0c85c3c6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  TEMP position of a non-lval vreg operand, else -1.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  trivial, no program.

**Open.**  nothing

## `smul_census`

- hash: e2ff091448
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Counts per TEMP the operand mentions (all non-NOP quads) and its definitions (saturating at 2) and last def index.

**Needs.**  1. every slot that holds a vreg is counted (mentions never undercount)
2. defs counted from dest slot of every has_dest op

**Checked by.**  1: smul_nops (matches pool slot set; ASM_INPUT is a pool op so asm uses are counted). 2: line 82-90

**Tried.**  p1/p2 with shared temps (x*x, ext reused, asm-free); no diff.

**Open.**  stale counts after earlier fusion are only overcounts (conservative).

## `smul_word_value`

- hash: c9ca604ba7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for a non-lval, non-complex INT32 vreg value.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  trivial, no program.

**Open.**  nothing

## `smul_value_stable`

- hash: 7ce9c59a0d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  1 if no label in (from,to] and no non-lval redefinition of v's vreg in (from,to).

**Needs.**  1. no jump target in (from,to]
2. no def of v between
3. k==to skipped is safe (MUL reads before writing)

**Checked by.**  1: line 108-109. 2: 112-114 (incl. ASM_OUTPUT as has_dest). 3: operand read precedes dest write

**Tried.**  p1 f8,f9 (ext then redefinition of source, conditional redefinition), f6 (?: labels): same. The label return (code.md line 109) never ran in p1/p2: no label fell between the extension and the multiply.

**Open.**  Redefinition by an ASM_OUTPUT of a vreg lval or by calls clobbering is not modelled; vregs are not clobbered by calls.

## `smul_half`

- hash: 6586284604
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Decides whether operand op is the bottom/top signed half of a register s, giving s and the extension to drop.

**Needs.**  1. ext def d is unique, before use, op's temp has a mention
2. d is SBFX 16 bits at lsb 0/16 or SAR 16 on an INT32 word s
3. s unchanged from d to use, straight-line
4. fallback INT16 signed vreg: bottom half is the value

**Checked by.**  1: line 129-132 (mentions, ndefs, def_idx<use). 2: 136-144. 3: smul_value_stable line 146. 4: line 156

**Tried.**  p1 f1-f9, p2 g1-g7: same at O1/O2/Os. Line 158-159 (INT16 fallback) not reached: the front end already extends shorts.

**Open.**  INT16 fallback never exercised.

## `smul_set_ops`

- hash: 423a9dbc4f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Appends n operands to the pool and points q at them.

**Needs.**  pool capacity ensured; q->operand_base valid until next compaction

**Checked by.**  tcc_ir_pool_ensure line 167; pool_add copies

**Tried.**  None

**Open.**  none

## `smul_try`

- hash: a4ac0337ca
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Rewrites a MUL/MLA whose operands are halfwords into SMUL/SMLA xy and drops extensions whose last use it was.

**Needs.**  1. MUL/MLA 32-bit, no barrel shift, dest not lval
2. both operands halfwords via smul_half
3. new op number = base + 2*ha + hb matches enum order BB,BT,TB,TT
4. accumulator copied for MLA
5. extension NOPed only when no other reader (mentions==1); readers via census include same-MUL double use

**Checked by.**  1: 177-179. 2: 182-187. 3: smulxy enum order in tccir.h. 4: 189. 5: 202-203 using census (smul_census)

**Tried.**  p1 f3 (t*t double use), f4/f5 (ext also used elsewhere), f1 MLA-like: same. Chains where the source is itself an ext (stale count) are only conservative.

**Open.**  none

## `ra_fuse_smulxy`

- hash: 5e12fa4265
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pass driver: builds the census and runs smul_try on every instruction.

**Needs.**  1. runs after other IR rewrites; 2. temp count covers all TEMP positions

**Checked by.**  1: regalloc_entry.c line 3433. 2: c.ntemp from next_temporary_variable; positions >= ntemp are guarded (line 79, 85, 129, 202)

**Tried.**  p1/p2: same

**Open.**  none
