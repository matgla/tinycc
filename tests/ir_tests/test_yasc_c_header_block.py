"""`#pragma yasc c_header begin` .. `#pragma yasc c_header end` in a module.

The lines in between are compiled as any others (their macros work in the
module) and are also copied, as they are written, into the module's C header
(-fmodule-header=): the macros a module cannot export, and text for other
compilers and targets (an `#ifdef __x86_64__` stays).  docs/yasc/modules.md,
"The C header".
"""

import shutil
import subprocess

import pytest

from cross_includes import INCLUDE_FLAGS, ROOT

TCC = ROOT / "armv8m-tcc"
GCC = shutil.which("gcc")

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")


def _cc(tmp_path, name, body, *flags, ext=".yc"):
    src = tmp_path / (name + ext)
    src.write_text(body)
    return subprocess.run(
        [str(TCC), *INCLUDE_FLAGS, "-c", f"-fmodule-dir={tmp_path / 'ifc'}", *flags, str(src),
         "-o", str(tmp_path / (name + ".o"))],
        capture_output=True,
        text=True,
    )


def _header(tmp_path, body, *flags, name="m"):
    proc = _cc(tmp_path, name, body, f"-fmodule-header={tmp_path / 'inc'}", *flags)
    return proc, tmp_path / "inc" / (name + ".h")


def _error(proc):
    assert proc.returncode != 0, "expected a compile error"
    lines = [line.split("error: ", 1)[1] for line in proc.stderr.splitlines() if "error: " in line]
    assert lines, proc.stderr
    return lines[0]


MODULE = """module m;
#include <stddef.h>

#pragma yasc c_header begin
#define M_PATH "/etc/fstab"
#define M_TWICE(x) ((x) * 2)
#ifdef __x86_64__
#define M_WIDE 1
#endif
#pragma yasc c_header end

export public {
  size_t m_len(void);
}

size_t m_len(void) { return sizeof(M_PATH) - 1 + M_TWICE(0); }
"""

HEADER = """\
/* C header of yasc module m (m.yc), written by tcc -fmodule-header.
   Do not edit: it is written again when the module's interface changes. */
#ifndef YASC_MODULE_M_H
#define YASC_MODULE_M_H
#include <stddef.h>

#ifndef YASC_MODULE_M_BLOCKS

#define M_PATH "/etc/fstab"
#define M_TWICE(x) ((x) * 2)
#ifdef __x86_64__
#define M_WIDE 1
#endif
#endif

#ifdef __YASC__
#pragma yasc import m
#else
size_t m_len(void);
#endif

#endif
"""


def test_block_goes_into_the_header_as_written(tmp_path):
    proc, hdr = _header(tmp_path, MODULE)
    assert proc.returncode == 0 and not proc.stderr, proc.stderr
    assert hdr.read_text() == HEADER


def test_blocks_keep_their_order(tmp_path):
    body = """\
module m;
#pragma yasc c_header begin
#define FIRST 1
#pragma yasc c_header end
#pragma yasc c_header begin
/* second */
#define SECOND (FIRST + 1)
#pragma yasc c_header end
export public {
  int f(void);
  int g(void);
}

int f(void) { return FIRST; }
int g(void) { return SECOND; }
"""
    proc, hdr = _header(tmp_path, body)
    assert proc.returncode == 0 and not proc.stderr, proc.stderr
    text = hdr.read_text()
    assert "#define FIRST 1\n/* second */\n#define SECOND (FIRST + 1)\n" in text
    assert "c_header" not in text
    assert text.index("SECOND (FIRST") < text.index("#ifdef __YASC__") < text.index("int f(void);")


def test_block_text_is_not_preprocessed(tmp_path):
    # an #include and a macro that names another stay as they are
    body = """module m;
#pragma yasc c_header begin
#include <stddef.h>
#define M_SIZE sizeof(size_t)
#pragma yasc c_header end
export public {
  int m_size(void);
}

int m_size(void) { return M_SIZE; }
"""
    proc, hdr = _header(tmp_path, body)
    assert proc.returncode == 0 and not proc.stderr, proc.stderr
    assert "#include <stddef.h>\n#define M_SIZE sizeof(size_t)\n" in hdr.read_text()


@pytest.mark.skipif(GCC is None, reason="needs gcc")
def test_header_serves_another_compiler(tmp_path):
    proc, hdr = _header(tmp_path, MODULE)
    assert proc.returncode == 0, proc.stderr
    use = tmp_path / "use.c"
    use.write_text(f'#include "{hdr}"\n'
                   "#ifndef M_WIDE\n#error the x86_64 arm of the block is lost\n#endif\n"
                   "int main(void) { return m_len() == sizeof(M_PATH) - 1 + M_TWICE(0) ? 0 : 1; }\n")
    out = subprocess.run([GCC, "-c", str(use), "-o", str(tmp_path / "use.o")], capture_output=True, text=True)
    assert out.returncode == 0, out.stderr


def test_an_imported_block_keeps_the_module_line_numbers(tmp_path):
    # the block's text is compiled again in the importer's own buffer: it is
    # numbered as the module's file, so the error names line 7 of m.yc and not
    # a line of that buffer
    body = (("module m;\n"
             "\n"
             "#define NEED_ME 7\n"
             "\n"
             "#pragma yasc c_header begin\n"
             "#define OK_MACRO 1\n"
             "int q = NEED_ME;\n"
             "#pragma yasc c_header end\n"
             "export public {\n"
             "  int f(void);\n"
             "}\n"
             "\n"
             "int f(void) { return OK_MACRO; }\n"))
    proc = _cc(tmp_path, "m", body)
    assert proc.returncode == 0, proc.stderr
    proc = _cc(tmp_path, "u", "module u;\nimport m;\n")
    assert proc.returncode != 0, proc.stderr
    assert "m.yc:7:" in proc.stderr and "'NEED_ME' undeclared" in proc.stderr


def test_without_module_header_nothing_is_written(tmp_path):
    proc = _cc(tmp_path, "m", MODULE)
    assert proc.returncode == 0 and not proc.stderr, proc.stderr
    assert not (tmp_path / "inc").exists()
    proc = _cc(tmp_path, "m", MODULE, "-fsyntax-only", f"-fmodule-header={tmp_path / 'inc'}")
    assert proc.returncode == 0 and not proc.stderr, proc.stderr
    assert not (tmp_path / "inc").exists()


def test_preprocess_only_drops_the_markers(tmp_path):
    src = tmp_path / "m.yc"
    src.write_text(MODULE)
    out = subprocess.run([str(TCC), *INCLUDE_FLAGS, "-E", str(src)], capture_output=True, text=True)
    assert out.returncode == 0, out.stderr
    assert "c_header" not in out.stdout
    assert 'sizeof("/etc/fstab")' in out.stdout


def test_bare_pragma_yasc_still_marks_the_file(tmp_path):
    # a C file: `#pragma yasc` alone makes it yasc (a plain pointer result is an error)
    body = "#pragma yasc\nvoid *f(void) { return 0; }\n"
    proc = _cc(tmp_path, "c", body, "-ccompat", ext=".c")
    assert "plain pointer" in _error(proc)


def test_c_header_does_not_make_a_c_file_yasc(tmp_path):
    body = "#pragma yasc c_header begin\n#define X 1\n#pragma yasc c_header end\nvoid *f(void) { return 0; }\nint q = X;\n"
    proc = _cc(tmp_path, "c", body, "-ccompat", ext=".c")
    assert proc.returncode == 0 and not proc.stderr, proc.stderr


def test_outside_a_module_warns(tmp_path):
    body = "int f(void);\n#pragma yasc c_header begin\n#define X 1\n#pragma yasc c_header end\nint f(void) { return X; }\n"
    proc, hdr = _header(tmp_path, body, name="plain")
    assert proc.returncode == 0, proc.stderr
    assert "outside a module" in proc.stderr
    assert not hdr.exists()


@pytest.mark.parametrize("body,message", [
    ("module m;\n#pragma yasc c_header end\n", "'#pragma yasc c_header end' without a begin"),
    ("module m;\n#pragma yasc c_header begin\n#pragma yasc c_header begin\n",
     "'#pragma yasc c_header begin' inside another (begun on line 2)"),
    ("module m;\n#pragma yasc c_header begin\n#define X 1\nexport public {\n  int f(void);\n}\n\nint f(void) { return X; }\n",
     "'#pragma yasc c_header begin' (line 2) has no '#pragma yasc c_header end'"),
    ("module m;\n#pragma yasc c_header\n", "'#pragma yasc c_header' takes 'begin' or 'end'"),
    ("module m;\n#pragma yasc c_header start\n", "'#pragma yasc c_header' takes 'begin' or 'end'"),
])
def test_errors(tmp_path, body, message):
    assert _error(_cc(tmp_path, "m", body)) == message


def test_only_in_the_module_file(tmp_path):
    (tmp_path / "part.h").write_text("#pragma yasc c_header begin\n#define X 1\n#pragma yasc c_header end\n")
    proc = _cc(tmp_path, "m", "module m;\n#include \"part.h\"\nexport public {\n  int f(void);\n}\n\nint f(void) { return X; }\n")
    assert _error(proc) == ("'#pragma yasc c_header' belongs in the module's own file, "
                            "not in an #include'd one")


def test_line_directive_inside_is_reported(tmp_path):
    body = ("module m;\n"
            "#pragma yasc c_header begin\n"
            "#line 100\n"
            "#define X 1\n"
            "#pragma yasc c_header end\n"
            "export public {\n"
            "  int f(void);\n"
            "}\n"
            "\n"
            "int f(void) { return X; }\n")
    proc, _ = _header(tmp_path, body)
    assert "cannot be read back" in _error(proc)
