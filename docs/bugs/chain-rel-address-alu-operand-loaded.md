# A captured variable's folded address used directly as an ALU operand is loaded instead of computed

**Status:** open · **Severity:** correctness (miscompile, latent: no C source reaches it today) · **Found:** 2026-12-24 (while fixing overaligned-local-slot-not-aligned) · **Reported by:** claude-sonnet-5-6

## Summary
In a nested function, an IR operation such as `T <-- Addr[StackLoc[-32745]] AND #-16` (the address of a captured
object plus a constant, folded into the operand itself) is emitted as `ldr.w rX, [sl, #-9]` followed by the AND:
the word at that address is read where the address is meant.

## Reproducer
Not reachable from C that was tried (casts and `&s.m` of a captured object materialize the address first). Seen when
the front end retyped a raw `VT_LOCAL` address of a captured buffer to an integer and added a constant to it.

## Root cause
Pass: none (Thumb backend). The `MACH_OP_CHAIN_REL` operand with `is_lval == 0` reaching a data-processing source
is treated as a load (inferred from the disassembly; the function was not traced).
