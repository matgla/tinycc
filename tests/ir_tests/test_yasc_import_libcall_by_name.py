"""A library function imported from a yasc module is still the library
function: the calls tcc knows by name (strlen -> __tcc_strlen, strlen of a
literal folded, ...) treat `M.strlen` / `import M: strlen` / `import M *`
exactly as a plain `strlen` declaration.

An imported declaration's symbol is spelled `M.name` inside the compiler (its
C symbol is `name`), and the by-name screens compared that spelling: the call
stayed a plain `bl strlen`, so VRP's strnlen proof on __tcc_strlen never fired
and libgen.yc's dirname kept a slice check it does not need
(test_yasc_libgen.py::test_libgen_on_qemu at -O1 and up).
"""

import shutil
import subprocess
from pathlib import Path

import pytest

from cross_includes import INCLUDE_FLAGS

CURRENT_DIR = Path(__file__).parent
TCC = CURRENT_DIR.parent.parent / "armv8m-tcc"
OBJDUMP = shutil.which("arm-none-eabi-objdump")

pytestmark = [
    pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc"),
    pytest.mark.skipif(OBJDUMP is None, reason="needs arm-none-eabi-objdump"),
]

FLAGS = ["-fno-pic", "-mno-sb-relative-got"]

MODULE = """module mstr;
export public {
  size_t strlen(char s[:0]);
}
"""

USERS = {
    "qualified": "import mstr;\nsize_t h(char s[:0]);\nsize_t h(char s[:0]) { return mstr.strlen(s); }\n",
    "named": "import mstr: strlen;\nsize_t h(char s[:0]);\nsize_t h(char s[:0]) { return strlen(s); }\n",
    "star": "import mstr *;\nsize_t h(char s[:0]);\nsize_t h(char s[:0]) { return strlen(s); }\n",
}


def _cc(tmp_path, name, body, *flags):
    src = tmp_path / f"{name}.yc"
    src.write_text("#include <stddef.h>\n" + body)
    obj = tmp_path / f"{name}.o"
    proc = subprocess.run([str(TCC), *INCLUDE_FLAGS, *FLAGS, "-c", *flags, str(src), "-o", str(obj)],
                          capture_output=True, text=True)
    assert proc.returncode == 0, proc.stderr
    dis = subprocess.run([OBJDUMP, "-dr", str(obj)], capture_output=True, text=True, check=True).stdout
    return dis.split("Disassembly of section", 1)[-1]  # not the header: the test's path names strlen


@pytest.mark.parametrize("opt", ["-O0", "-O1", "-O2", "-Os"])
@pytest.mark.parametrize("form", sorted(USERS))
def test_imported_strlen_is_strlen(tmp_path, form, opt):
    ifc = f"-fmodule-dir={tmp_path}"
    _cc(tmp_path, "mstr", MODULE, ifc)
    plain = _cc(tmp_path, "plain", "size_t strlen(char s[:0]);\n" + USERS["named"].split("\n", 1)[1], opt)
    assert "__tcc_strlen" in plain, plain
    dis = _cc(tmp_path, "user", USERS[form], opt, ifc)
    assert "__tcc_strlen" in dis, dis


@pytest.mark.parametrize("opt", ["-O1", "-O2"])
def test_imported_strlen_of_a_literal_folds(tmp_path, opt):
    ifc = f"-fmodule-dir={tmp_path}"
    _cc(tmp_path, "mstr", MODULE, ifc)
    dis = _cc(tmp_path, "user", "import mstr;\nsize_t k(void);\nsize_t k(void) { return mstr.strlen(\"abcd\"); }\n",
              opt, ifc)
    assert "strlen" not in dis and "movs\tr0, #4" in dis, dis


def test_imported_strcpy_is_fortified_by_name(tmp_path):
    """-ffortify checks strcpy by name: an imported one too"""
    ifc = f"-fmodule-dir={tmp_path}"
    _cc(tmp_path, "mcpy", "module mcpy;\nexport public {\n  char *borrows(d) strcpy(out char d[?], char s[:0]);\n}\n",
        ifc)
    dis = _cc(tmp_path, "user", "import mcpy;\nvoid use(char *b);\nvoid c(char s[:0]);\n"
              "void c(char s[:0]) { char b[8] = undefined; @discard(mcpy.strcpy(b, s)); use(b); }\n", "-O1", "-ffortify",
              ifc)
    assert "__tcc_fortify_strcpy" in dis, dis
