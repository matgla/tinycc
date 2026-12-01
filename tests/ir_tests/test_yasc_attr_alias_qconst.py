"""tcc's <iso646.h>, C23's bool, attribute aliases and `const?` parameters:

- <iso646.h> is tcc's own header.  In yasc it says `#pragma tcc iso646`, and
  and, or, not ... are operators from there on (words, not macros); without
  it they are names.  C gets the macros.
- C23's `bool` keyword is _Bool: a value becomes 0 or 1.
- `alias __packed = __attribute__((__packed__));`,
  `alias __yl_nonnull(...) = __attribute__((__nonnull__(__VA_ARGS__)));`: an
  attribute alias, a macro that cannot be defined again with another body;
  importers and the C header get its `#define`.
- `long f(char *s, out const? char *borrows(s) *?endptr, int base);`: the
  caller's const (C23's QChar).  The C header gets the standard prototype and,
  for C23, a const twin chosen by _Generic.

docs/yasc_modules.md, "Aliases" and "The caller's const".
"""

import shutil
import struct
import subprocess

import pytest

from cross_includes import INCLUDE_FLAGS, ROOT

TCC = ROOT / "armv8m-tcc"
GCC = shutil.which("gcc")
OBJDUMP = shutil.which("arm-none-eabi-objdump")

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")


def _cc(tmp_path, name, body, *flags, ext=".yc"):
    src = tmp_path / (name + ext)
    src.write_text(body)
    return subprocess.run(
        [str(TCC), *INCLUDE_FLAGS, "-c", "-Wno-missing-prototypes", f"-fmodule-dir={tmp_path / 'ifc'}", *flags,
         str(src), "-o", str(tmp_path / (name + ".o"))],
        capture_output=True,
        text=True,
    )


def _error(proc):
    assert proc.returncode != 0, "expected a compile error"
    lines = [line.split("error: ", 1)[1] for line in proc.stderr.splitlines() if "error: " in line]
    assert lines, proc.stderr
    return lines[0]


def _data(obj):
    out = subprocess.run([OBJDUMP, "-s", "-j", ".data", str(obj)], capture_output=True, text=True,
                         check=True).stdout
    words = []
    for line in out.splitlines()[4:]:
        parts = line.split()
        words += [w for w in parts[1:5] if len(w) <= 8 and all(c in "0123456789abcdef" for c in w)]
    return bytes.fromhex("".join(words))


@pytest.mark.skipif(not OBJDUMP, reason="needs arm-none-eabi-objdump")
def test_iso646_words_are_operators(tmp_path):
    proc = _cc(tmp_path, "i", "#include <iso646.h>\n"
               "int a = (6 and 3) or not 1;\n"
               "int b = compl 6 bitand 3;\n"
               "int c = (5 xor 1) bitor 8;\n"
               "int d = 2 not_eq 3;\n")
    assert proc.returncode == 0, proc.stderr
    assert struct.unpack_from("<iiii", _data(tmp_path / "i.o"), 0) == (1, 1, 12, 1)


def test_iso646_words_are_names_without_the_header(tmp_path):
    proc = _cc(tmp_path, "n", "int and(int x) { return x; }\nint g(void) { int or = 1; return and(or); }\n")
    assert proc.returncode == 0, proc.stderr


@pytest.mark.skipif(not GCC, reason="needs gcc")
def test_iso646_header_serves_c(tmp_path):
    src = tmp_path / "c.c"
    src.write_text("#include <iso646.h>\nint f(int a, int b) { return (a and b) or not a; }\n")
    proc = subprocess.run([GCC, "-std=c11", "-Wall", "-Werror", "-fsyntax-only", f"-I{ROOT / 'include'}", str(src)],
                          capture_output=True, text=True)
    assert proc.returncode == 0, proc.stderr


@pytest.mark.skipif(not OBJDUMP, reason="needs arm-none-eabi-objdump")
@pytest.mark.parametrize("ext, flags", [(".yc", ()), (".c", ("-ccompat", "-std=c23"))])
def test_bool_is_zero_or_one(tmp_path, ext, flags):
    """C23's bool keyword is _Bool: it was int, so 1 << 26 stayed 1 << 26."""
    proc = _cc(tmp_path, "b", "bool b = 1u << 26;\nint s = sizeof(bool);\n", *flags, ext=ext)
    assert proc.returncode == 0, proc.stderr
    assert struct.unpack_from("<Bxxxi", _data(tmp_path / "b.o"), 0) == (1, 1)


ATTRS = """module at;
export public {
  alias __packed = __attribute__((__packed__));
  alias __aligned(x) = __attribute__((__aligned__(x)));
  alias __always_inline = __inline__ __attribute__((__always_inline__));
  alias __THROW = ;
  alias __yl_c_api(auto n, ...) = __attribute__((__aligned__(n)));
  constexpr if (defined(__GNUC__) || defined(__TINYC__)) {
    alias __yl_nonnull(...) = __attribute__((__nonnull__(__VA_ARGS__)));
  } else {
    alias __yl_nonnull(...) = ;
  }
  constexpr if (__has_attribute(__no_such_attribute__)) {
    alias __yl_odd = __attribute__((__no_such_attribute__));
  } else {
    alias __yl_odd = ;
  }
  struct pk { char c; int i; } __packed;
}
"""


def _attrs(tmp_path):
    proc = _cc(tmp_path, "at", ATTRS, f"-fmodule-header={tmp_path / 'inc'}")
    assert proc.returncode == 0, proc.stderr
    return (tmp_path / "inc" / "at.h").read_text()


def test_attr_alias_header(tmp_path):
    text = _attrs(tmp_path)
    for line in [
        "#define __packed __attribute__((__packed__))",
        "#define __aligned(x) __attribute__((__aligned__(x)))",
        "#define __always_inline __inline__ __attribute__((__always_inline__))",
        "#define __yl_c_api(n, ...) __attribute__((__aligned__(n)))",
        "#if defined ( __GNUC__ ) || defined ( __TINYC__ )",
        "#define __yl_nonnull(...) __attribute__((__nonnull__(__VA_ARGS__)))",
        "#if __has_attribute ( __no_such_attribute__ )",
        "#define __yl_odd __attribute__((__no_such_attribute__))",
        "#pragma tcc yasc_constexpr __packed",
    ]:
        assert line + "\n" in text, line
    # each arm its own text: the else arms are empty
    assert "#else\n#define __yl_nonnull(...) \n#endif" in text
    assert "#else\n#define __yl_odd \n#endif" in text


@pytest.mark.skipif(not OBJDUMP, reason="needs arm-none-eabi-objdump")
def test_attr_alias_applies_in_importers(tmp_path):
    _attrs(tmp_path)
    proc = _cc(tmp_path, "u", "import at *;\nstruct q { char c; int i; } __packed __aligned(8);\n"
               "int s1 = sizeof(struct pk), s2 = sizeof(struct q);\n"
               "int f(const char *p) __yl_nonnull(1) __THROW;\n")
    assert proc.returncode == 0, proc.stderr
    assert struct.unpack_from("<ii", _data(tmp_path / "u.o"), 0) == (5, 8)


def test_attr_alias_one_meaning(tmp_path):
    proc = _cc(tmp_path, "r", "alias __pk = __attribute__((__packed__));\n#define __pk 1\n")
    assert proc.returncode != 0


def test_attr_alias_target_is_declaration_words(tmp_path):
    assert "the target is declaration words" in _error(_cc(tmp_path, "w", "alias __pk = __attribute__((x)) y;\n"))


QC = """module qc;
export public {
  long qc_strtol(char *s, out const? char *borrows(s) *?endptr, int base);
}
long qc_strtol(char *s, out const? char *borrows(s) *?endptr, int base) {
  unused(base);
  if (endptr)
    *endptr = s + 1;
  return 0;
}
"""


def _qc(tmp_path):
    proc = _cc(tmp_path, "qc", QC, f"-fmodule-header={tmp_path / 'inc'}")
    assert proc.returncode == 0, proc.stderr
    return (tmp_path / "inc" / "qc.h").read_text()


def test_qconst_callers(tmp_path):
    _qc(tmp_path)
    proc = _cc(tmp_path, "u", "import qc *;\n"
               "long a(inout char *s) { char *p = s; return qc_strtol(s, &p, 10) + *p; }\n"
               "long b(char *s) { const char *p = s; return qc_strtol(s, &p, 10) + *p; }\n"
               "long c(char *s) { return qc_strtol(s, nullptr, 10); }\n")
    assert proc.returncode == 0, proc.stderr
    bad = _cc(tmp_path, "x", "import qc *;\nlong d(char *s) { int *?p = nullptr; return qc_strtol(s, &p, 10); }\n")
    assert bad.returncode != 0


def test_qconst_header(tmp_path):
    text = _qc(tmp_path)
    assert "long qc_strtol(char const * s, char * * endptr, int base)" in text
    assert "#if __STDC_VERSION__ >= 202311L && !defined(__cplusplus)\n" in text
    assert ('long __yasc_cg_qc_strtol(char const * s, const char * * endptr, int base) __asm__("qc_strtol");\n'
            in text)
    assert ("#define qc_strtol(s, endptr, base) _Generic((endptr), const char * *: __yasc_cg_qc_strtol, "
            "default: qc_strtol)(s, endptr, base)\n") in text
    assert "const ?" not in text


@pytest.mark.skipif(not GCC, reason="needs gcc")
@pytest.mark.parametrize("std, ok", [("c2x", True), ("c11", False)])
def test_qconst_header_serves_c(tmp_path, std, ok):
    """C23 C gets the const twin; C11 keeps the standard prototype (a const
    end is then the error C11 says it is)."""
    _qc(tmp_path)
    src = tmp_path / "c.c"
    src.write_text('#include "qc.h"\n'
                   "long a(char *s) { char *p; return qc_strtol(s, &p, 10) + *p; }\n"
                   "long b(const char *s) { const char *p; return qc_strtol(s, &p, 10) + *p; }\n")
    proc = subprocess.run([GCC, f"-std={std}", "-Wall", "-Werror", "-fsyntax-only", f"-I{tmp_path / 'inc'}",
                           str(src)], capture_output=True, text=True)
    assert (proc.returncode == 0) == ok, proc.stderr


QT = """module qt;
export public {
  constexpr if (__x86_64__) {
    typedef long qt_max;
    typedef unsigned qt_wc;
  } else {
    typedef long long qt_max;
    typedef int qt_wc;
  }
  @unimplemented("not yet")
  qt_max qt_strto(qt_wc *s, out const? qt_wc *borrows(s) *?endptr, int base);
}
qt_max qt_strto(qt_wc *s, out const? qt_wc *borrows(s) *?endptr, int base) {
  unused(base);
  if (endptr)
    *endptr = s;
  return 0;
}
"""


def _qt(tmp_path):
    proc = _cc(tmp_path, "qt", QT, f"-fmodule-header={tmp_path / 'inc'}")
    assert proc.returncode == 0, proc.stderr
    return (tmp_path / "inc" / "qt.h").read_text()


def test_qconst_twin_keeps_typedef_names(tmp_path):
    """The twin is spelt as the prototype is (intmax_t, wchar_t), not as the
    types the generating target resolves them to: the header serves other
    targets, where they differ.  It carries @unimplemented too."""
    text = _qt(tmp_path)
    assert ('__yasc_unimplemented("not yet") qt_max __yasc_cg_qt_strto(qt_wc const * s, const qt_wc * * endptr, '
            'int base) __asm__("qt_strto");\n') in text
    assert ("#define qt_strto(s, endptr, base) _Generic((endptr), const qt_wc * *: __yasc_cg_qt_strto, "
            "default: qt_strto)(s, endptr, base)\n") in text


@pytest.mark.skipif(not GCC, reason="needs gcc")
def test_qconst_twin_typedefs_serve_another_target(tmp_path):
    """The ARM cross writes the header; x86_64 gcc's C23 reads it, where
    qt_max is long and qt_wc unsigned."""
    _qt(tmp_path)
    src = tmp_path / "c.c"
    src.write_text('#include "qt.h"\n'
                   "qt_max a(const qt_wc *s) { const qt_wc *p; return qt_strto(s, &p, 10) + *p; }\n"
                   "static_assert(_Generic(qt_strto((const qt_wc *)0, (const qt_wc **)0, 0), qt_max: 1, "
                   "default: 0));\n")
    proc = subprocess.run([GCC, "-std=c2x", "-Wall", "-Werror", "-Wno-deprecated-declarations", "-fsyntax-only",
                           f"-I{tmp_path / 'inc'}", str(src)], capture_output=True, text=True)
    assert proc.returncode == 0, proc.stderr


def test_qconst_is_a_parameters(tmp_path):
    assert "is a parameter's" in _error(_cc(tmp_path, "g", "const? char *g;\n"))


MA = """module ma;
export public {
  struct ts { long tv_sec; long tv_nsec; };
  struct st {
    int st_mode;
    struct ts st_atim;
    struct ts st_mtim;
    alias st_atime = st_atim.tv_sec;
    alias st_mtime = st_mtim.tv_sec;
  };
}
"""


def test_member_alias(tmp_path):
    """`alias st_atime = st_atim.tv_sec;` in a struct: in yasc the name reads as
    the path (only after '.' / '->' on that struct: no global macro); the C
    header gets POSIX's `#define`."""
    proc = _cc(tmp_path, "ma", MA, f"-fmodule-header={tmp_path / 'inc'}")
    assert proc.returncode == 0, proc.stderr
    text = (tmp_path / "inc" / "ma.h").read_text()
    assert "#define st_atime st_atim.tv_sec\n" in text and "#define st_mtime st_mtim.tv_sec\n" in text
    assert "alias" not in text.split("#else", 1)[1]
    use = _cc(tmp_path, "u", "import ma *;\nlong f(inout struct st *p, struct st s) { p->st_atime = 5; "
              "return p->st_atime + s.st_mtime; }\nint st_atime = 3;\n")
    assert use.returncode == 0, use.stderr
    bad = _cc(tmp_path, "b", "struct q { int a; alias b = c.d; };\n")
    assert "is no member declared above it" in _error(bad)
