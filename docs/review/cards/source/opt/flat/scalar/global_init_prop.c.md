# source/opt/flat/scalar/global_init_prop.c

## `tcc_ir_opt_global_init_prop`

- hash: 2d54a15aa8
- status: draft
- report: global-init-ignores-alias-symbol.md, global-init-param-shadows-reloc-target.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Rewrites a load (or an lval symbol operand) of a const or never-written static global into an immediate read from the section data, or into `&Target+addend` for one ABS32 relocation of a const object.

**Needs.**
1. The object's value at run time equals the bytes in the section: const, or static, never written (also through any other name of the object: alias, block-scope extern, asm label) and address never taken.
2. Not volatile (symbol or member access), not weak/tentative/dllimport, not VLA.
3. Non-const static is folded only at TU end, when every writer has been seen.
4. The read width and extension match the access, not just the destination (narrow loads, signedness).
5. The bytes read lie inside the section data (or bss = 0); reads partially overlapping a relocation are not folded.
6. Folding a pointer needs the relocation exactly at the offset, ABS32, 4 bytes, const object, and the target Sym must be the symbol the relocation names.
7. Complex/long double operands are not folded to one scalar.

**Checked by.**
1. line 74/87 for the same Sym only: write or address through an alias NOTHING (bug); through a block-scope extern is the known global-init-ignores-write-through-block-extern.md; address in a static initialiser is guarded (a1, a2 not folded).
2. lines 53, 57, 59, 65.
3. lines 85-96.
4. lines 117-141 (result type from dest or operand; a4, e3 same).
5. lines 142-144, 152-199.
6. lines 169-190; the name lookup at 179-180 is NOTHING (bug: parameter shadowing).
7. line 43.

**Tried.**
- Struct assignment, array element store, store via pointer into array, asm output operand: all guarded or not reached (c3, c4, d4 "missed" = guarded by possibly_written at line 74; c2 not encodable by tcc -O0).
- Narrow signed/unsigned loads, packed/bitfield const structs, const zero arrays, const pointer tables with data and function pointers (a4, e1, e3: same; e2 differs at -O0 already, a packed long long -O0 issue, not this pass).
- Local static and block-scope local shadowing the reloc target (b1, b5): same.

**Open.**
- Written through an asm label (d3 was same, only partly exercised); FDPIC/-fPIC relocation kinds not tried (judge builds -fno-pic).
- Static written only from inline asm "=m" could not be tried: tcc -O0 cannot encode the operand.
- Lines 142-143 offset arithmetic with negative addends not attacked.
