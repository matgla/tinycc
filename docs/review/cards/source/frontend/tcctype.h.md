## `tcc_is_64bit_type`

- hash: 5fa584d987
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.** Returns non-zero iff the basic type (`t & VT_BTYPE`) is `VT_DOUBLE`, `VT_LDOUBLE`, or `VT_LLONG`.

**Needs.** None beyond the types for scalar ARMv8-M (`VT_DOUBLE`, `VT_LDOUBLE`, `VT_LLONG`, including 33..64-bit `_BitInt` whose container `VT_BTYPE` is `VT_LLONG`; callers `arm-thumb-call.c:5758` handles scalar FP ops and `call.c:3015` relies on `inline_sig_has_unbindable_type` to exclude `_Complex` and `VT_VECTOR`).

**Checked by.** Checked at `tcctype.h:25-29` and callers `source/backend/arch/arm/thumb/arm-thumb-call.c:5758` and `source/frontend/gen/builtin/call.c:3015` (with `inline_sig_has_unbindable_type` at `call.c:2591`).

**Tried.**
- `out/tcc_64bit_ok.c` (`same`, 3/3 lines ran): `always_inline` calls passing dereferenced `*p` of `long long`, `double`, and `unsigned _BitInt(48)` match hosts at all `-O` levels.
- `out/cfloat_inline.c` (`same`, 3/3 lines ran): `always_inline` with `_Complex float` is kept as a normal call.
- `out/cfloat_cgoto.c` (`hit` at `-O1/-O2/-Os` compile error): `static inline` with `&&label` and `_Complex float` reaches `call.c:3015` without `inline_sig_has_unbindable_type`, hitting open bug `docs/bugs/inline-label-addr-complex-sig-not-refused.md`.

**Open.** Nothing beyond `docs/bugs/inline-label-addr-complex-sig-not-refused.md` (in `call.c`).
