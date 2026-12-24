# The compiler dies of SIGSEGV on six gcc.dg files

**Status:** partial (1, 2, 3 fixed; 5 already fixed; 4 and 6 not verified — gcc.dg files not present in this checkout)

Not wrong code: the compiler reads a null or stale pointer. All at every -O level; the IR checks are not involved. The short
forms were cut down from the files by dropping tokens while the crash stayed, so some start with an error that the parser
recovers from. Compile with `-ccompat -w -c`.

1. **FIXED** `gcc.dg/pr14649-1.c` (`nop_or_rollback_call_params` / `funcall_drop_folded_call`): guard `if (!tcc_state->ir) return;` when a call is folded in a file-scope constant expression.

   ```c
   double atan(double);
   const double pi = 4*atan(1.0);
   ```

2. **FIXED** `gcc.dg/cpp/_Pragma6.c` (`pp_run_pragma_text`): save/restore the global `tokstr_buf` around pragma parsing so expanding a macro inside `_Pragma(...)` does not clobber the outer macro expansion buffer. Now reports `error: malformed #pragma directive` instead of crashing.

   ```c
   #define push bar
   #define foo _Pragma ("pack(push)")
   foo
   int i;
   ```

3. **FIXED** `gcc.dg/dfp/pragma-float-const-decimal64-3.c` (`pragma_parse`): use `next_nomacro()` in the `#pragma STDC` branch (per C11 6.10.6) so a macro with the same name does not infinitely recurse. Now compiles with `rc=0`.

   ```c
   #define PRAGMA(x) _Pragma(#x)
   #define FLOAT_CONST_DECIMAL64 PRAGMA(STDC FLOAT_CONST_DECIMAL64)
   FLOAT_CONST_DECIMAL64
   ```

4. `gcc.dg/cleanup-1.c` (`global_identifier_push` from `parse_attribute`): cleanup of a name that is not an identifier of
   a function, after other errors.
5. **ALREADY FIXED** `gcc.dg/atomic-invalid-2.c` (`find_field` from `unary_member`): `int f(int o) { return o.v; }` now cleanly reports `error: struct or union expected` (`rc=1`).
6. `gcc.dg/tree-ssa/ssa-copyprop-2.c` (`unary_primary`): an asm "i" operand with `__builtin_constant_p` over a
   `__typeof(__builtin_choose_expr(...))` cast.

Direction: 1 to 3 are input that a user can write by accident; 4 to 6 are error recovery. Each wants a test of its own.

**Fix complexity:** M (estimate by GLM-5.4 from the report and the code it names: Cause not isolated: six separate null or stale pointer derefs in different frontend functions (unary_funcall_body, macro_subst, global_identifier_push, find_field, unary_primary), each probably a small guard but needing its own trace.)
