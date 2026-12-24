# source/frontend/gen/builtin/fortify.c

## `fortify_calls_mark`

- hash: 36e4c7bad5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the innermost live FortifyCall, a rewind point.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  none (trivial)

**Open.**  nothing

## `fortify_calls_unwind`

- hash: 5cad7e87e8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees every FortifyCall begun after MARK, restoring the objsize context of a call stopped mid-argument.

**Needs.**  1. fortify_live chain reaches MARK (MARK is an ancestor or NULL)
2. objsize_leave is paired with exactly one objsize_enter
3. the dangling fortify_cur_call is cleared

**Checked by.**  1. recover.c: mark is taken from the same chain; the loop stops on NULL otherwise
2. in_ctx set in fortify_arg_before, cleared in fortify_arg (lines 78-79)
3. line 80

**Tried.**  Only reachable on error recovery; the judge never reached lines 76-82 (no -O0 recovery program). Not run.

**Open.**  Interaction with objsize_calls_unwind (runs first, recover.c:268): if both restore objsize_rec, the order against nested calls was not examined.

## `fortify_macro_on`

- hash: bf3b4ed739
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Reads _FORTIFY_SOURCE's definition: 0 if undefined or level 0, 1 otherwise.

**Needs.**  1. a literal 0 spelling is recognised as off
2. undefined macro = off

**Checked by.**  1. line 105 strcmp("0"), 106 cv.i; a `00`, `0x0`, `(0)` or `0L` spelling returns 1 (line 108/105) -- fortify turns on where gcc's level is 0
2. line 92

**Tried.**  Not run: a false 'on' only adds checks that fire on a real overflow; no valid program changes (judge reaches 94-108 not at all in my programs besides p2/p4 which use level 2).

**Open.**  Spelling variants of zero left unprobed: a false 'on' is not a miscompile of a valid program.

## `fortify_on`

- hash: 149138944b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Whether fortify checks are active: option value, or (auto) always outside ccompat and by the macro in ccompat.

**Needs.**  none beyond the types

**Checked by.**  trivial (a wrong 'yes' only adds checks)

**Tried.**  trivial

**Open.**  nothing

## `fortify_wanted`

- hash: eb3192cde7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Wrapper of fortify_on for chk.c.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  none (trivial)

**Open.**  nothing

## `fortify_apply_attrs`

- hash: 29d40154d9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Merges a declaration's cstr-args bitmask and access attributes (mode, ptr idx, size idx) into the symbol's facts, replacing the mode of an entry with the same indexes.

**Needs.**  1. an entry for the same (ptr,size) indexes takes the later mode
2. no entry is lost silently beyond FORTIFY_MAX_ACCESS
3. fort_cstr only grows (never cleared by a redeclaration)

**Checked by.**  1. lines 132-136
2. NOTHING: line 137 drops the entry when the table is full (only fewer checks)
3. line 127 |=

**Tried.**  2: a drop only removes a check, never adds a wrong one; no program written. Verifier's out/p5.c (_FORTIFY_SOURCE 2: library strcpy/strcat into char[16], an access(write_only,1,2) callee, a null_terminated_string_arg(1) callee on a stack buffer and on a const global) `same`, 9 of 12 lines (133-136, the same-index replace, not run).

**Open.**  Same pointer with two different size indexes is two entries: both checked.

## `param_type`

- hash: 5f46f4e64a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Type of parameter I via sym_first, NULL past the list.

**Needs.**  1. the list is loaded (spilled prototypes)
2. I >= 0

**Checked by.**  1. sym_first line 146
2. callers pass a[1]-1 with a[1]>=1 (check a[1]>=1 at fortify_call_begin 213 is implied by !ptr_param on index -1 -> while(p && i--) with i=-1 would walk the whole list! see Open)

**Tried.**  none

**Open.**  fortify_call_begin line 213: a[1]==0 gives param_type(fsym,-1); `i--` is true for -1, so the loop walks to the end and returns NULL: answer 'not a pointer', safe.

## `ptr_param`

- hash: dd72a77102
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when parameter I exists and is a pointer.

**Needs.**  none beyond the types

**Checked by.**  trivial (a 'no' skips the check)

**Tried.**  none (trivial)

**Open.**  nothing

## `fortify_str_kind`

- hash: 1924bf2b0f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Classifies FSYM as the C library's strcpy/stpcpy or strcat by name, so the call gets a destination-size string check.

**Needs.**  1. FSYM really is the library function, not a user's own
2. prototype has two pointer parameters
3. a yasc M.strcpy is the library's

**Checked by.**  1. line 181 only if the user's definition is already in the symbol table at the call; a definition AFTER the call is NOTHING
2. lines 173-175
3. line 178

**Tried.**  1: p4.c (definition after call, _FORTIFY_SOURCE 2): tcc -O0 aborts, hosts print 195 -> o0; p1/p2 (o0, rc 1) show string.c's __tcc_strcpy redirect, which ignores the program's strcpy whatever the order (verifier: `U __tcc_strcpy` with the definition before the call too). Not a bug: a program defining strcpy (a reserved external identifier, C11 7.1.3) with non-library semantics has undefined behaviour; the report fortify-str-kind-own-strcpy-defined-later.md was rejected in verification. For a strcpy with the library's semantics the check and the redirect give the same result.

**Open.**  A static or inline user strcpy is excluded by VT_STATIC only for declarations seen static.

## `fortify_call_begin`

- hash: 5e760a1070
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Opens a FortifyCall for a direct call whose callee has cstr/access facts (or is strcpy/strcat), computing which arguments to inspect and how many to parse.

**Needs.**  1. only when -ffortify is on and the call is real code (no nocode, no reverse args)
2. want holds only pointer parameters within the list
3. nargs covers the size argument of every wanted access
4. the FortifyCall is linked in fortify_live for unwind
5. fsym is the library's strcpy when str_kind

**Checked by.**  1. line 194, 201
2. 208, 213 ptr_param
3. 216-219
4. 224-225
5. fortify_str_kind: NOTHING for a later definition (see its card)

**Tried.**  5: p4.c (o0, program UB: own strcpy, see fortify_str_kind). Verifier's out/p5.c (_FORTIFY_SOURCE 2: library strcpy/strcat into char[16], an access(write_only,1,2) callee, a null_terminated_string_arg(1) callee on a stack buffer and on a const global) `same`, 37 of 40 lines.

**Open.**  fc->obj[] size vs a[2] up to 32 not examined; fc->f points into the facts table which a nested declaration could realloc (not examined).

## `fortify_arg_before`

- hash: 6dd5568aa4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Enters an objsize context before a wanted argument is parsed.

**Needs.**  1. the enter is matched by fortify_arg or unwind
2. i < 32

**Checked by.**  1. in_ctx flag; unwind line 78
2. line 237

**Tried.**  Verifier's out/p5.c (_FORTIFY_SOURCE 2: library strcpy/strcat into char[16], an access(write_only,1,2) callee, a null_terminated_string_arg(1) callee on a stack buffer and on a const global) `same`, 5 of 5 lines.

**Open.**  Argument i parsed twice (retry/recovery) would enter twice with in_ctx already 1 and lose `saved`: not examined.

## `fortify_arg`

- hash: e91d55fbc5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records the argument's object info and leaves the objsize context.

**Needs.**  1. in_ctx implies i is the wanted argument
2. i indexes obj[]

**Checked by.**  1. in_ctx set only for wanted i, cleared here
2. i below the call's nargs; obj size not read

**Tried.**  Verifier's out/p5.c (_FORTIFY_SOURCE 2: library strcpy/strcat into char[16], an access(write_only,1,2) callee, a null_terminated_string_arg(1) callee on a stack buffer and on a const global) `same`, 6 of 6 lines.

**Open.**  obj[] bound for i>=32: in_ctx is 0 then, so no write.

## `push_objsize`

- hash: af3ac343c3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pushes the known (or run-time) object size of argument I; 0 when unknown.

**Needs.**  1. the recorded ObjInfo belongs to argument I
2. -1 sentinel means unknown

**Checked by.**  1. fortify_arg filled obj[i]
2. line 262

**Tried.**  Verifier's out/p5.c (_FORTIFY_SOURCE 2: library strcpy/strcat into char[16], an access(write_only,1,2) callee, a null_terminated_string_arg(1) callee on a stack buffer and on a const global) `same`, 6 of 7 lines.

**Open.**  The fortify-dynamic-object-size-read-after-later-args report concerns objsize_push_dynamic (callee), not this wrapper.

## `rodata_terminated`

- hash: 82b2485e61
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: deciding

**Says.**  True when a read-only symbol's bytes from the argument's offset contain a NUL within N bytes, so the string check can be skipped.

**Needs.**  1. the object is a defined, read-only, initialised PROGBITS symbol
2. off in range, at+n inside written data
3. the bytes are final (not patched later)

**Checked by.**  1. lines 277-283
2. 285-287
3. read-only qualifier: sh_flags no WRITE; a const object whose initialiser is finalised before the call (at+n<=data_offset)

**Tried.**  Not run by p0-p4; reasoning: any writes are UB on const. Verifier's out/p5.c (_FORTIFY_SOURCE 2: library strcpy/strcat into char[16], an access(write_only,1,2) callee, a null_terminated_string_arg(1) callee on a stack buffer and on a const global) `same`, 10 of 13 lines.

**Open.**  A const array defined later than the call is UNDEF at the call: no skip (safe). `const` object in .rodata aliasing a mutable pointer not tried.

## `check_cstr`

- hash: ca01885a83
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: deciding

**Says.**  Emits a call to __tcc_fortify_str(ptr, size) with the arg's bound for a cstr-attribute argument.

**Needs.**  1. skipped only when the string is provably terminated inside its object
2. pointer evaluated once
3. the size is pushed above the pointer in the right order

**Checked by.**  1. 296 rodata_terminated
2. gv at 300-308
3. 309-310

**Tried.**  Not reached by p0-p4. Verifier's out/p5.c (_FORTIFY_SOURCE 2: library strcpy/strcat into char[16], an access(write_only,1,2) callee, a null_terminated_string_arg(1) callee on a stack buffer and on a const global) `same`, 11 of 16 lines.

**Open.**  vtop-1 lvalue handling with a volatile pointer not tried.
