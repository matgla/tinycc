# The compiler dies of SIGSEGV on six gcc.dg files

Not wrong code: the compiler reads a null or stale pointer. All at every -O level; the IR checks are not involved. The short
forms were cut down from the files by dropping tokens while the crash stayed, so some start with an error that the parser
recovers from. Compile with `-ccompat -w -c`.

1. `gcc.dg/pr14649-1.c` (`unary_funcall_body`): a call in a constant expression.

   ```c
   double atan(double);
   const double pi = 4*atan(1.0);
   ```

2. `gcc.dg/cpp/_Pragma6.c` (`macro_subst` under `pragma_parse`): the pragma's own word is an object-like macro.

   ```c
   #define push bar
   #define foo _Pragma ("pack(push)")
   foo
   int i;
   ```

3. `gcc.dg/dfp/pragma-float-const-decimal64-3.c`: a pragma that names the macro being expanded.

   ```c
   #define PRAGMA(x) _Pragma(#x)
   #define FLOAT_CONST_DECIMAL64 PRAGMA(STDC FLOAT_CONST_DECIMAL64)
   FLOAT_CONST_DECIMAL64
   ```

4. `gcc.dg/cleanup-1.c` (`global_identifier_push` from `parse_attribute`): cleanup of a name that is not an identifier of
   a function, after other errors.
5. `gcc.dg/atomic-invalid-2.c` (`find_field` from `unary_member`): `atomic_flag_clear_explicit(i, order)` with `i` an
   `atomic_int *`, which has no such member.
   Split out with a one-line reproducer (`int f(int o) { return o.v; }`): [member-access-on-non-struct-segfault.md](member-access-on-non-struct-segfault.md).
6. `gcc.dg/tree-ssa/ssa-copyprop-2.c` (`unary_primary`): an asm "i" operand with `__builtin_constant_p` over a
   `__typeof(__builtin_choose_expr(...))` cast.

Direction: 1 to 3 are input that a user can write by accident; 4 to 6 are error recovery. Each wants a test of its own.

**Fix complexity:** M (estimate by GLM-5.4 from the report and the code it names: Cause not isolated: six separate null or stale pointer derefs in different frontend functions (unary_funcall_body, macro_subst, global_identifier_push, find_field, unary_primary), each probably a small guard but needing its own trace.)
