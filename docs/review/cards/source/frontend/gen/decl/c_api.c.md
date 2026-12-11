# source/frontend/gen/decl/c_api.c

## `yasc_capi_of`

- hash: ed8b618d10
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the C function type recorded as c_api(...) for function type FREF, or NULL.

**Needs.**  none beyond the types

**Checked by.**  trivial: a NULL or missing facts slot gives NULL (l.232-233).

**Tried.**  none

**Open.**  nothing

## `yasc_api_of`

- hash: 531b64c28e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the yasc function type recorded by yasc_c_api(...) for function type FREF, or NULL.

**Needs.**  none beyond the types

**Checked by.**  trivial: NULL-safe (l.238-239).

**Tried.**  none

**Open.**  nothing

## `yasc_capi_fnptr_ok`

- hash: 62245e5a85
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  1 when SRC is a function type that said c_api(...) and DST is exactly that C function type, else 0.

**Needs.**  1. SRC is a function (not a pointer) type.
2. c_api type is compared with DST including qualifiers (is_compatible_types).

**Checked by.**  1. l.471 tests VT_BTYPE == VT_FUNC before reading src->ref.
2. l.477.

**Tried.**  none: a NO answer falls through to the normal checks, so it is safe; only a wrong YES hides a warning, and that needs is_compatible_types to be wrong.

**Open.**  The caller (assign_check.c:1173) was not read for whether DST is already the pointee type.

## `yasc_capi_attr_forget`

- hash: dc5f47591a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Drops pending yasc_c_api attributes owned by AD when AD starts a new declaration.

**Needs.**  none beyond the types

**Checked by.**  trivial: owner compare (l.524).

**Tried.**  none

**Open.**  nothing

## `yasc_capi_attr_apply`

- hash: fe44c8abc6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Takes the pending yasc_c_api(n,T) attributes owned by AD and, for a function type, records a copy of the function type with the yasc result and parameter types in its facts (yasc_api_ref).

**Needs.**  1. The pending list belongs to this AD and is consumed once, so a later declarator of the same declaration does not inherit it.
2. Only function types without a yasc type yet are rewritten.
3. Slot n names an existing parameter; result slot 0.
4. Each yasc type fits the C type (pointer levels, qualifiers, arrays, slices).
5. np = 0 and arrays are sized at least 1; the buffers are freed.
6. A parameter of function or array type is converted as the C one is.

**Checked by.**  1. l.536-539 clear owner and n before the early returns.
2. l.540.
3. l.559-565.
4. l.553, 568 via capi_mismatch.
5. l.545-546, 580-581.
6. l.566.

**Tried.**  Program out/a1.c: two declarators, attribute on the first only, with a C-side const char* against yasc char*; judge `same`, 27 of 40 lines. Not run: the mismatch warning lines (553-557, 569-573) and the no-such-parameter line 563 (they need -Wyasc-c-api diagnostics). Read the parser (yasc_capi_attr_parse): n is bounded 0..255 and at most 8 attributes, so the a[8] array cannot overflow.

**Open.**  The redeclaration merge (yasc_capi_merge) and the facts key (type ref address) under sym_park_proto were not examined; no hit and no new bug found.

## `yasc_capi_yasc_type`

- hash: 016e69df26
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns yasc_api_of(F).

**Needs.**  none beyond the types

**Checked by.**  trivial.

**Tried.**  none

**Open.**  nothing
