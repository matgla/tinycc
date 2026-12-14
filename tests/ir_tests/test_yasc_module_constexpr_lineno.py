"""An exported declaration is kept whatever line it is on.

The module writer tells `export constexpr` from other declarations by looking
for the `constexpr` token.  It must look at tokens: a declaration's token string
also holds line numbers, and one of them equals the token's number.
"""

import subprocess

import pytest

from cross_includes import INCLUDE_FLAGS, ROOT

TCC = ROOT / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

# well past the number of any keyword token
NAMES = [f"f{i}" for i in range(1500)]


def _cc(tmp_path, name, body, *flags):
    src = tmp_path / (name + ".yc")
    src.write_text(body)
    return subprocess.run(
        [str(TCC), *INCLUDE_FLAGS, f"-fmodule-dir={tmp_path / 'ifc'}", *flags, "-c", str(src),
         "-o", str(tmp_path / (name + ".o"))],
        capture_output=True, text=True, timeout=60)


def test_every_line_keeps_its_declaration(tmp_path):
    (tmp_path / "ifc").mkdir()
    (tmp_path / "inc").mkdir()
    module = "module m;\nexport public {\n" + "".join(f"int {n}(void);\n" for n in NAMES) + "}\n"
    r = _cc(tmp_path, "m", module, "-fmodule-interface", f"-fmodule-header={tmp_path / 'inc'}")
    assert r.returncode == 0, r.stderr

    header = (tmp_path / "inc" / "m.h").read_text()
    assert [n for n in NAMES if f"int {n}(void);" not in header] == []

    user = "import m *;\nint use(void) {\n  int s = 0;\n" + "".join(
        f"  s += {n}();\n" for n in NAMES) + "  return s;\n}\n"
    r = _cc(tmp_path, "user", user, "-Werror", "-Wno-missing-prototypes")
    assert r.returncode == 0, r.stderr
