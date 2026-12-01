"""`c_api(T)` on a function pointer's result (docs/yasc_c_api.md).

    int create(const void *?@(view, c_api(void *)) (*start)(inout void *?arg), inout void *?arg);

yasc sees a callback whose result is read-only, as a yasc function's view
result is; C callers see POSIX's `void *(*start)(void *arg)`.  A yasc function
with a plain view result fits the callback, the module's C header says the C
type, and a C caller passes a plain C function.  T may not say const where the
yasc declaration may write through the result.
"""

import subprocess

import pytest

from cross_includes import INCLUDE_FLAGS, ROOT

TCC = ROOT / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

CREATE = ("int create(const void *?@(view, c_api(void *)) (*start)(inout void *?arg),\n"
          "           inout void *?arg)")

MODULE = f"""module m;
export public {{
  {CREATE};
}}
{CREATE} {{
  return start(arg) != nullptr;
}}
"""


def _cc(tmp_path, name, body, *flags, ext=".yc"):
    src = tmp_path / (name + ext)
    src.write_text(body)
    return subprocess.run(
        [str(TCC), *INCLUDE_FLAGS, "-Werror", "-Wall", "-Wno-missing-prototypes", f"-fmodule-dir={tmp_path}",
         *flags, "-c", str(src), "-o", str(tmp_path / (name + ".o"))],
        capture_output=True, text=True, timeout=60)


def test_a_yasc_function_fits_the_callback(tmp_path):
    src = (CREATE + ";\n"
           "static void *?view start(inout void *?arg) { return arg; }\n"
           "int use(void) { int x = 0; return create(start, &x); }\n")
    r = _cc(tmp_path, "y", src)
    assert r.returncode == 0, r.stderr


def test_the_c_declaration_is_the_same_function(tmp_path):
    src = (CREATE + ";\n"
           "#pragma tcc c_begin\n"
           "int create(void *(*start)(void *arg), void *arg);\n"
           "#pragma tcc c_end\n")
    r = _cc(tmp_path, "y", src)
    assert r.returncode == 0, r.stderr


def test_c_header_and_c_caller(tmp_path):
    (tmp_path / "inc").mkdir()
    r = _cc(tmp_path, "m", MODULE, "-fmodule-interface", f"-fmodule-header={tmp_path / 'inc'}")
    assert r.returncode == 0, r.stderr
    header = " ".join((tmp_path / "inc" / "m.h").read_text().split())
    assert "int create(void * (* start) (void * arg), void * arg)" in header, header
    assert "c_api" not in header, header
    user = ('#include "m.h"\n'
            "static void *start(void *arg) { return arg; }\n"
            "int use(void) { int x = 0; return create(start, &x); }\n")
    r = _cc(tmp_path, "c", user, "-ccompat", f"-I{tmp_path / 'inc'}", ext=".c")
    assert r.returncode == 0, r.stderr
    # a yasc importer keeps the yasc type
    r = _cc(tmp_path, "y", "import m *;\n"
            "static void *?view start(inout void *?arg) { return arg; }\n"
            "int use(void) { int x = 0; return create(start, &x); }\n")
    assert r.returncode == 0, r.stderr


def test_c_may_not_say_const_where_yasc_writes(tmp_path):
    src = "int create(void *?@(view, c_api(const void *)) (*start)(inout void *?arg), inout void *?arg);\n"
    r = _cc(tmp_path, "y", src)
    assert r.returncode != 0
    assert "c_api(const void *) cannot stand for 'void *?view': it is const for C callers" in r.stderr, r.stderr
