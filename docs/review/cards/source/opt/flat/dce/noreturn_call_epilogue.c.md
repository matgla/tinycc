# source/opt/flat/dce/noreturn_call_epilogue.c

## `call_is_noreturn`

- hash: 3004acac8d
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Trivial adapter: returns `tcc_ir_callee_is_noreturn` for `FUNCCALLVAL`/`FUNCCALLVOID` instruction `q`'s `src1` symbol.

**Needs.**  None beyond the types (`q` is a `FUNCCALLVAL`/`FUNCCALLVOID` whose `src1` is either a `Sym` or non-sym indirect operand, where `tcc_ir_op_src1_sym` returns `NULL`).

**Checked by.**  `noreturn_call_epilogue.c:50-52, 91-96` (only called on `FUNCCALLVAL`/`FUNCCALLVOID`).

**Tried.**  `out/p03_noreturn_epilogue_cgoto.c` (2/2 lines covered).

**Open.**  Nothing (indirectly affected by `noreturn-collapse-publishes-noreturn-on-shared-function-type.md` in `noreturn_collapse.c` via `tcc_ir_callee_is_noreturn`).

## `tcc_ir_opt_noreturn_call_epilogue_suppress`

- hash: 52b74e80a3
- status: draft
- report: noreturn-call-epilogue-suppress-ignores-switch-and-indirect-exits.md
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Sets `ir->noreturn = 1` (suppressing epilogue emission in `codegen.c:7867`) when a function has no `RETURN*`, ends in a noreturn `FUNCCALL*` (ignoring trailing `CALLSEQ_END`/`NOP`), and has no branch leaving past that call.

**Needs.**
1. No `RETURNVALUE` or `RETURNVOID` exists in `ir`.
2. The last live op (ignoring trailing `NOP` and `CALLSEQ_END`) is a `FUNCCALLVAL`/`FUNCCALLVOID` to a `noreturn` callee.
3. No `JUMP`/`JUMPIF` targets `< 0`, `>= n`, or `> last_idx`.
4. No `SWITCH_TABLE` entry or `default_target` targets past `last_idx` (or `>= n`).
5. No `IJUMP` (`goto *p`) or `asm goto` (`ir->func_has_asm_goto`) branches past `last_idx` (to the implicit return at `n`).

**Checked by.**
1. `noreturn_call_epilogue.c:45-49, 56`.
2. `noreturn_call_epilogue.c:60-76, 96-97`.
3. `noreturn_call_epilogue.c:79-94`.
4. NOTHING — `out/p02_noreturn_epilogue_switch.c` (`hit`).
5. NOTHING — `out/p03_noreturn_epilogue_cgoto.c` (`hit`) and `out/p05_noreturn_epilogue_asmgoto.c` (`hit`).

**Tried.**  `out/p02_noreturn_epilogue_switch.c`, `out/p03_noreturn_epilogue_cgoto.c`, `out/p05_noreturn_epilogue_asmgoto.c` (all three `hit` at `-O2`/`-Os`, pass with `-O2 -fno-dce`; 36/48 lines covered).

**Open.**  Also relies on `tcc_ir_callee_is_noreturn` not falsely reporting noreturn via shared `type.ref` (`noreturn-collapse-publishes-noreturn-on-shared-function-type.md`).
