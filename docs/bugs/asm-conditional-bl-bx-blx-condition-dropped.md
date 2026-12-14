# Inline asm `bleq` / `bxeq` / `blxne` outside an IT block assemble as unconditional `bl` / `bx` / `blx`

**Status:** open · **Severity:** diagnostic (invalid asm accepted; the condition is silently dropped, so the code runs a branch that must not be taken) · **Found:** 2026-12-11 (Sonnet review of `thumb_branch`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The condition of a conditional `bl`, `bx` or `blx` is read (`THUMB_GET_CONDITION_FROM_STATE`) but only the `b` case uses it.
The other three emit the unconditional instruction and the condition is lost without a diagnostic. Thumb has no
conditional `bl`/`bx`/`blx` encoding: GNU as refuses all three outside an IT block ("thumb conditional instruction should
be in IT block"). Inside an IT block (`it eq; bleq f`) tcc is right (verified: `bf08 it eq; bleq`).

## Reproducer
`out/bl_cond_dropped.c` and `out/bx_cond_dropped.c` (judge verdict `o0`, the expected value is stated in the program). Core:
```
asm volatile("movs r1, %1\n cmp r1, #1\n bleq Lcall\n b Ldone\n Lcall: movs %0, #1\n bx lr\n Ldone: nop\n" ...);   // x = 0
```
cmp 0,#1 is not-equal, so `bleq` must not call.

| program | stated (ARM semantics) | GNU as | tcc (any level; asm text is not optimized) |
|---|---|---|---|
| bl_cond_dropped.c | 0 | error: should be in IT block | 1 (`bl` taken) |
| bx_cond_dropped.c | 7 | error: should be in IT block | 0 (`bx` taken) |

Disassembly of `cmp r0,#1; blxne r3; bleq f; bxeq r2` from tcc -O0: `blx r3`, `bl f`, `bx r2`, no diagnostic.

## Root cause
Pass: none (inline assembler). source/backend/arch/arm/thumb/arm-thumb-asm.c: thumb_branch, `case TOK_ASM_bx` (3982-3988),
`case TOK_ASM_blx` (3990-3996), `case TOK_ASM_bl` (3998-3999): `condition` / `thumb_conditional_scope` are never consulted.
Missing condition: a `bl`, `bx` or `blx` with a condition other than AL outside an IT block must be refused.

Wider: the same holds for non-branch instructions. `cmp %1,#1; addeq %0,%0,#1` outside an IT block assembles as an
unconditional `add.w` (verified by disassembly), where GNU as also refuses it. Only `b` has conditional encodings
(T1/T3); every other conditional mnemonic outside an IT block should be an error, which is best checked once in the
dispatcher (the opcode function near line 4175, after `thumb_conditional_scope` is decremented) for every token but `b`.

## Regression lock
none.

## Likely fix
In the dispatcher after the IT-scope decrement: `if (THUMB_GET_CONDITION_FROM_STATE() != 0xe && thumb_conditional_scope == 0 && token != TOK_ASM_b) tcc_error("thumb conditional instruction should be in IT block");`
(`thumb_conditional_scope` is still > 0 for the last instruction of an IT block at that point: `it` sets it to 2 and the
first instruction decrements it to 1, so `it eq; bleq f` stays accepted). A narrower fix puts the same test in the three
cases of thumb_branch.

**Fix complexity:** S
