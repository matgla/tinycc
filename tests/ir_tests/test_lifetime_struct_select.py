"""-Wlifetime: `c ? a : b` of borrowing structs borrows what either arm does, at
every level.  The selected address, defined once per arm, was not followed.
"""

import re
import subprocess
from pathlib import Path

import pytest

TCC = Path(__file__).parents[2] / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

SOURCE = """\
#pragma yasc
void free(drop void *?owned p);
char *owned make(void);
struct span borrows(t) { const char *borrows(t) p; };
struct span borrows(src) span_of(char *src);
struct tokenizer borrows(text) { const char *borrows(text) pos; int n; };
struct tokenizer borrows(src) tok_init(char *src);
void inc(inout int *p);
int t1(int c);
int t2(int c);
int t3(int c);
int t4(void);

int t1(int c) {
    char *owned b1 = make();
    char *owned b2 = make();
    struct span s = c ? span_of(b1) : span_of(b2);
    free(b1);
    int r = *s.p;
    free(b2);
    return r;
}
int t2(int c) {
    char *owned b1 = make();
    char *owned b2 = make();
    struct tokenizer s = c ? tok_init(b1) : tok_init(b2);
    free(b1);
    int r = *s.pos;
    free(b2);
    return r;
}
int t3(int c) {
    char *owned b1 = make();
    char *owned b2 = make();
    struct tokenizer x = tok_init(b1);
    struct tokenizer y = tok_init(b2);
    struct tokenizer s = c ? x : y;
    free(b1);
    int r = *s.pos;
    free(b2);
    return r;
}
int t4(void) {
    char *owned b = make();
    struct tokenizer t = tok_init(b);
    inc(&t.n);
    free(b);
    return *t.pos;
}
int t5(int c);
int t6(int c, int d);
int t7(int c);
int t5(int c) { /* clean: used before */
    char *owned b1 = make();
    char *owned b2 = make();
    struct tokenizer s = c ? tok_init(b1) : tok_init(b2);
    int r = *s.pos;
    free(b1);
    free(b2);
    s = tok_init("x");
    return r + *s.pos;
}
int t6(int c, int d) {
    char *owned b1 = make();
    char *owned b2 = make();
    char *owned b3 = make();
    struct span s = c ? span_of(b1) : d ? span_of(b2) : span_of(b3);
    free(b1);
    free(b2);
    free(b3);
    return *s.p;
}
int t7(int c) { /* clean */
    char *owned b1 = make();
    char *owned b2 = make();
    struct span s = c ? span_of(b1) : span_of(b1);
    free(b2);
    int r = *s.p;
    struct span u = c ? span_of("a") : span_of("b");
    free(b1);
    return r + *u.p;
}
"""

MAY = "'s' may be used after '%s', which it may borrow from, was freed"
WANT = [
    (19, MAY % "b1"),
    (28, MAY % "b1"),
    (39, MAY % "b1"),
    (48, "'t' is used after 'b', which it borrows from, was freed"),
    (71, MAY % "b3"),
]


@pytest.mark.parametrize("level", ["-O0", "-O1", "-O2", "-Os"])
def test_a_selected_struct_borrows_from_both_arms(tmp_path, level):
    src = tmp_path / "t.yc"
    src.write_text(SOURCE)
    proc = subprocess.run([str(TCC), "-Wlifetime", "-fmax-errors=0", level, "-c", str(src), "-o", str(tmp_path / "t.o")],
                          capture_output=True, text=True)
    got = [(int(n), m) for n, m in re.findall(r":(\d+): error: (.*)", proc.stderr)]
    assert got == WANT, proc.stderr
