# `?` of a nullable pointer typedef in a `constexpr if` arm leaks into the C header

**Status:** open · **Severity:** correctness (invalid generated C header) · **Found:** 2026-12-10 (review of yasc_cif_decl_piece, by hand: the judge cannot write a module header) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A typedef with a nullable pointer `(*?name)` inside a `constexpr if` arm is written into the module's C header
with the `?` kept: `typedef int (* ? cfn_t) (int);`. The same typedef outside a `constexpr if` is written
`typedef int(* fn_t) (int);`. The C header does not compile where the arm's `#if` is true.

## Reproducer
`out/m.yc` (program path in DIR):
```
module m;
export public {
  typedef int (*?fn_t)(int);
  constexpr if (__arm__) {
    typedef int (*?cfn_t)(int);
  }
  int m_f(void);
}
int m_f(void){return 1;}
```
`armv8m-tcc -c -fmodule-dir=ifc -fmodule-header=inc m.yc` (every level: front end): m.h holds
```
typedef int(* fn_t) (int);
#if __arm__
typedef int (* ? cfn_t) (int);
#endif
```
`gcc -fsyntax-only -D__arm__=1 m.h`: `error: expected identifier or '(' before '?' token`.
Any C unit that includes m.h on ARM fails.

## Root cause
Pass: none (front end, module header). source/frontend/gen/decl/module.c: yasc_cif_typedef (1327; the text is built at 1339-1341) builds the header text from raw tokens
(`get_tok_str` of every token) and never goes through the stripping of `?` / yasc qualifiers that the ordinary export piece does
(yasc_export_piece, c_qskip / ptr_quals path). yasc_cif_decl_piece (4246) then stores that text verbatim.

## Regression lock
none.

## Likely fix
In yasc_cif_typedef drop `?` (and other yasc-only words) when appending to `text`, as the export-piece path does;
or build the text from the c-header token string that path produces.

Missing condition: every yasc-only token (`?` on a pointer, `owned`/`view` words) is removed from the text a `constexpr if` typedef puts into the C header.

**Fix complexity:** S
