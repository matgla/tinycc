"""A constexpr function may name a typedef, or a struct, union or enum tag after
its keyword
(`sizeof(struct h)`, as <sys/socket.h>'s CMSG_LEN does): the C header's macro
reads it, so it is not an unknown name -- and it is not replaced by a parameter
of the same spelling."""

import shutil
import subprocess

import pytest

from cross_includes import INCLUDE_FLAGS, ROOT

TCC = ROOT / "armv8m-tcc"
GCC = shutil.which("gcc")

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

MODULE = """module w;
export public {
  struct h { int a; int b; };
  union u { int a; long long b; };
  constexpr unsigned HLEN(unsigned n) { return sizeof(struct h) + n; }
  constexpr unsigned ULEN(unsigned n) { return sizeof(union u) + n; }
  typedef unsigned short half;
  constexpr unsigned TLEN(unsigned n) { return sizeof(half) + n; }
}
int buf[HLEN(4)];
"""


def test_tag_in_constexpr_function(tmp_path):
    src = tmp_path / "w.yc"
    src.write_text(MODULE)
    proc = subprocess.run(
        [str(TCC), *INCLUDE_FLAGS, "-c", f"-fmodule-dir={tmp_path / 'ifc'}", f"-fmodule-header={tmp_path / 'inc'}",
         str(src), "-o", str(tmp_path / "w.o")],
        capture_output=True, text=True)
    assert proc.returncode == 0, proc.stderr
    header = (tmp_path / "inc" / "w.h").read_text()
    assert "sizeof(struct h)" in header
    assert "sizeof(union u)" in header
    if GCC:
        user = tmp_path / "user.c"
        user.write_text('#include "w.h"\n_Static_assert(HLEN(4) == 12, "h");\n'
                        '_Static_assert(ULEN(1) == 9, "u");\n'
                        '_Static_assert(TLEN(1) == 3, "t");\n')
        c = subprocess.run([GCC, "-fsyntax-only", "-I", str(tmp_path / "inc"), str(user)],
                           capture_output=True, text=True)
        assert c.returncode == 0, c.stderr
