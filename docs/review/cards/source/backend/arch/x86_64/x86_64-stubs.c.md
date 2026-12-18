## `x86_64_unimplemented`

- hash: e373a8f856
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Prints the unimplemented backend hook name and `funcname` to `stderr` and aborts.

**Needs.**  none beyond the types (its `STUB` callers in `x86_64-stubs.c` must not be reached by valid `x86_64` programs).

**Checked by.**  `source/backend/arch/x86_64/x86_64-stubs.c:13-17`.

**Tried.**  none (abort stub).

**Open.**  nothing.
