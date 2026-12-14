# The .rodata template probe drops a side effect in a constant-valued initializer element

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-11 (Sonnet review of `decl_init_template`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
For a local array over 256 bytes, `decl_init_template` parses the initializer under `nocode_wanted++`, so the code of
an element expression is not emitted. If the element's value is still a plain constant (`({ g = k; 5; })`), the probe
accepts it, the memcpy from .rodata is emitted, and the element's side effect never runs. An automatic initializer
may contain runtime expressions; the per-element path would have run `g = k`.

## Reproducer
`out/t2.c`:
```c
#define R4 1,2,3,4
#define R16 R4,R4,R4,R4
volatile int g;
__attribute__((noinline)) int f(int k)
{
  int a[] = {({ g = k; 5; }), R16, R16, R16, R16, 7};
  ...sum a...
}
main: g = 0; f(9); print g
```
| | output (`f(9)` sum / g) |
|---|---|
| gcc, clang (-m32) | `172` / `9` |
| tcc -O0, -O1, -O2, -Os | `172` / `0` |

Judge verdict `o0`; the other levels were run with tcc_run (QEMU). The same program with one `R16` (an array of 18
ints, 72 bytes: no template) prints `52` / `9` at -O0, so the per-element path is right.

## Root cause
Pass: none (front end).
source/frontend/gen/init/alloc.c: decl_init_template, lines 542-544 (probe under nocode_wanted) and 555-561
(accept). Missing condition: the probe may succeed only if parsing the initializer emitted no code and had no side
effect (a statement expression, an assignment or call whose value is discarded inside a constant-valued expression).

## Regression lock
none

## Likely fix
Count IR instructions (or set a flag from the points that suppress code under nocode_wanted: stores, calls,
statement-expression bodies) during the probe, and set `const_probe_failed` when any was dropped.
(Root cause from reading the code: the probe at 542-544 is the only place the element is parsed when the template is
taken; not confirmed with an IR dump.)
**Fix complexity:** M
