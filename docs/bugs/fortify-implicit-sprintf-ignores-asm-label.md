# -ffortify: a `sprintf` declared with an asm label for another function is still replaced by the C library check

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-11 (Sonnet review of `chk_implicit_call`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`chk_implicit_call` decides by the C name (`sprintf`, `vsprintf`) only. A declaration
`int sprintf(char *, const char *, ...) __asm__("mys");` names another symbol, defined here before the call, yet the
call becomes `__builtin___sprintf_chk` and runs the C library's code (or libtcc1's `__tcc_sprintf_chk`).

## Reproducer
`out/c2.c` (overflowing input, `o0`) and `out/c5.c` (fitting input, `o0`):
```c
int printf(const char *, ...);
int mys(char *d, const char *f, ...) { d[0] = 'q'; d[1] = 0; return 1; }
int sprintf(char *, const char *, ...) __asm__("mys");
__attribute__((noinline)) int f(int x) { char b[2]; int n = sprintf(b, "%d", x); return n + b[0]; }
int main(void) { printf("%d\n", f(1)); return 0; }   /* with #pragma comment(option, "-ffortify") */
```
| build | c5.c (f(1)) | c2.c (f(123456)) |
|---|---|---|
| hosts | `114` | `114` |
| tcc -O0, -O1, -O2, -Os (-ffortify) | `50` (libc sprintf wrote "1") | exit 1, `*** buffer overflow detected ***: terminated` |

`out/c6.c` (c5 without -ffortify) is `same`: only the fortify path is wrong.

## Root cause
Pass: none (front end, -ffortify). source/frontend/gen/builtin/chk.c:736-746 `chk_implicit_call`: the name test uses
`get_tok_str(fsym->v)` and the "defined here" test (745) looks at the ELF symbol of the declaration, which is not the
symbol of the asm label. (Inference from the source: the labelled `sprintf` Sym is a different Sym from `mys`, so
`elfsym(fsym)` does not see `mys`'s definition; not shown by a debugger run.)

Missing condition: a declaration with an asm label (`fsym->asm_label`) names a function of the program, not the C library's sprintf, and must be left alone.

## Regression lock
none

## Likely fix
Return 0 at the top when `fsym->asm_label` is set (and the label differs from the name).

Related, other cause: `fortify-own-sprintf-defined-after-call-fortified.md` (own definition after the call).

**Fix complexity:** S
