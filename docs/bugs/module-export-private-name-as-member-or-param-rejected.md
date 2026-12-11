# An export's member or parameter named like a private typedef or enumerator is refused

**Status:** open · **Severity:** rejects valid program · **Found:** 2026-12-10 (review of yasc_export_piece) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`yasc_export_piece` calls `yasc_check_piece_name` for every identifier of an exported piece. It
reports a private typedef or a private enum's enumerator wherever the name is spelled, also
when the name only declares a struct member or a parameter (its own namespace in C). A valid
module with `enum hid { HID_A }` / `typedef int hidt;` kept private and an export that has a
member or parameter of that name is refused with "an exported declaration uses ...".

## Reproducer
out/m1.c (member `HID_A`), out/m2.c (member and parameter `hidt`), out/m3.c (parameter
`HID_B`): each is a `#pragma yasc` module unit that states its output.
```
enum hid { HID_A, HID_B };                       // private
export public { struct s7 { int HID_A; int y; }; int main(void); }
```
Judge, tcc -O0 (all levels alike):
```
m1.c:6: error: an exported declaration uses 'HID_A' of a private enum: export the enum
m2.c:6: error: an exported declaration uses the private typedef 'hidt': export it
m3.c:6: error: an exported declaration uses 'HID_B' of a private enum: export the enum
```
Expected: they build and print `4 5 1`, `4 7`, `32`. The names are a member and a parameter,
not uses of the typedef or the enumerator (C and yasc give members and parameters their own scope).

## Root cause
source/frontend/gen/decl/module.c: yasc_export_piece line ~4571 calls yasc_check_piece_name(t, prev, in_body)
with no knowledge of whether `t` is in a declarator-name position (a member in an sbody, a parameter
name before ',' / ')' / '[', a local declared in an inline body). Only `prev == '.'` / `->` is excused,
and only for the in_body private-object checks, not for the typedef / enumerator checks.

## Regression lock
none.

## Likely fix
Missing condition: a name that is declared by the piece (member of an sbody, a parameter name) is not a use of the file-scope typedef or enumerator. Skip yasc_check_piece_name when `in_sbody` and the
name is not after a type (or when the name is followed by ',', ')', ';', '[', ':' at a parameter list /
struct body level and preceded by a type), and for enumerators in inline bodies when the local shadows.

**Fix complexity:** M

## Second way


**Status:** open · **Severity:** rejects valid program · **Found:** 2026-12-10 (review of yasc_check_piece_name) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`yasc_check_piece_name` looks up every identifier of an exported piece with `sym_find`. The `prev != '.' && prev != TOK_ARROW`
exemption exists only for the private function/object test at the end; the typedef and enumerator branches return earlier and
never look at `prev`, and nothing exempts a declarator name (member, parameter) either. A struct member or parameter that
merely shares its spelling with a private typedef (or an enumerator of a private enum) makes the export fail, though the
name lives in another namespace (member) or shadows the typedef (parameter) in C.

## Reproducer
out/a1.c (member), out/a4.c (parameter), out/a3.c (member vs private enumerator, inline `v.RED`), out/a2.c (member plus `p->T` in an inline body; it already fails at the member, so the `p->T` case is shown only by the source: the typedef branch returns before `prev` is looked at):
```
#pragma yasc
module a;
typedef int T;
export public {
  struct q { int T; };
  int get(struct q *p);
  int main(void);
}
...
```
tcc -O0: `a1.c:7: error: an exported declaration uses the private typedef 'T': export it` (line is also the next
declaration's, see the open next-line report). Expected: compiles, prints 3. Controls a1ctl.c (member renamed `U`) and a5.c
(no member named T) compile and run fine. a3: `error: an exported declaration uses 'RED' of a private enum`; a4 (`int f(int T)`)
rejected likewise.

| | a1 | a2 | a3 | a4 |
|---|---|---|---|---|
| stated output | 3 | 3 | 4 | 5 |
| tcc -O0 (judge `error`) | error line 7 (typedef T) | error line 7 (typedef T) | error line 7 (RED of a private enum) | error line 7 (typedef T) |
| tcc -O1 / -O2 / -Os | same error (front end) | same | same | same |

## Root cause
Pass: none (front end).
source/frontend/gen/decl/module.c: yasc_check_piece_name, lines 3953-3970: the typedef and IS_ENUM_VAL branches ignore `prev`
(. / ->) and the declaration position of the name.

Missing condition: the name is a reference (not after '.'/'->', not a member or parameter declarator name).

## Regression lock
none

## Likely fix
Skip names after '.' and '->' before the typedef/enum branches; skip a name that is being declared (a struct member, a
parameter name: the identifier that follows a type and is followed by `;` `,` `)` `[` `:` in a member/parameter list).
The existing test test_interface_names_that_are_fine says "members are not names", so a member named like a private typedef should be added to it.

**Fix complexity:** M
