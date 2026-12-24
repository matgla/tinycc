# Linker script: `ASSERT(expr, "message")` is accepted and never checked

**Status:** open · **Severity:** correctness (a failed assertion links silently) · **Found:** 2026-12-24 (while fixing `end = __end__`) · **Reported by:** claude-opus-5-6
**Fix complexity:** S

## Summary
`ASSERT(1 - 1, "must fail")` in SECTIONS links with exit code 0; GNU ld stops with "must fail". yasos.zig's
kernel scripts end with `ASSERT(__heap_start__ <= __heap_limit__, "kernel_ram overflowed (heap into stack)")`, which
therefore guards nothing.

## Root cause
`ld_parse_sections` (source/obj/tccld.c) has no case for ASSERT: a name followed by `(` is taken for an output section
header, so an output section called "ASSERT" is registered and the parenthesised text skipped as section flags.
The expression parser also has no comparison operators (`<=`, `<`, `==`, ...), `&&`, `||` or `?:`, so the kernel's
condition could not be evaluated either.

## Reproducer
```
SECTIONS
{
  .text : { *(.text*) } > flash
  ASSERT(1 - 1, "must fail")
}
```

## Fix direction
Add the comparison and logical operators, keep each ASSERT's text and message in LDScript, and evaluate them after
layout, at the end of `ld_update_symbol_values`, as `ld_script_eval_deferred` does for assignments.
