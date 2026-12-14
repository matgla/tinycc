"""yasc `c_api(T)`: the type C callers see in place of a yasc one
(docs/yasc_c_api.md).

    const char *?@(borrows(static), c_api(char *)) dlerror(void);

The body and yasc callers keep the yasc type; a regular-C declaration of the
same function is compared with the C type (either order), and the function
converts to a pointer of the C type.  T may differ from the yasc type in
const and volatile only: a pointer turned into an int, int into long or char
into int is an error, as is a C type that promises C callers const where the
yasc declaration may write.  `tcc -yasc-c-header` writes T in the C header
with __yl_c_api(n, yasc type), and -Wyasc-c-api reports C code that writes
through what the function handed it read-only.
"""

import subprocess
from pathlib import Path

import pytest

CURRENT_DIR = Path(__file__).parent
TCC = CURRENT_DIR.parent.parent / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

Y = "#pragma yasc\n"
DL = "const char *?@(borrows(static), c_api(char *)) dlerror(void);\n"
SCANDIR = ("struct dirent { int x; };\n"
           "int scandir(char *path, int (*?compar)(struct dirent *@(c_api(const struct dirent *)) *a,\n"
           "                                       struct dirent *@(c_api(const struct dirent *)) *b));\n")
ALPHASORT = ("int alphasort(struct dirent *@(c_api(const struct dirent *)) *a,\n"
             "              struct dirent *@(c_api(const struct dirent *)) *b);\n")


def _cc(tmp_path, src, *flags, name="t.c"):
    (tmp_path / name).write_text(src)
    return subprocess.run(
        [str(TCC), "-Wno-missing-prototypes", "-Wno-unused-parameter", *flags, "-c", str(tmp_path / name), "-o",
         str(tmp_path / "t.o")],
        capture_output=True,
        text=True,
    )


ACCEPTED = {
    "c_redecl_after": Y + DL + "#pragma tcc c_begin\nchar *dlerror(void);\n#pragma tcc c_end\n"
    "int u(void) { const char *?e = dlerror(); return e ? *e : 0; }\n",
    "c_redecl_before": Y + "#pragma tcc c_begin\nchar *dlerror(void);\n#pragma tcc c_end\n" + DL +
    "int u(void) { const char *?e = dlerror(); return e ? *e : 0; }\n",
    # the definition need not say it again; a C declaration after it still fits
    "definition": Y + DL + "const char *?borrows(static) dlerror(void) { return \"\"; }\n"
    "#pragma tcc c_begin\nchar *dlerror(void);\n#pragma tcc c_end\n",
    "function_pointer": Y + DL + "#pragma tcc c_begin\nstruct ops { char *(*err)(void); };\n"
    "struct ops o = { dlerror };\n#pragma tcc c_end\n",
    "param_array": Y + "int execv(char *path, char *@(view, c_api(char * const)) argv[]);\n"
    "#pragma tcc c_begin\nint execv(const char *path, char *const argv[]);\n#pragma tcc c_end\n",
    "out_inner_level": Y + "long sl(char *s, out const char *@(borrows(s), c_api(char *)) *?endptr, int b);\n"
    "#pragma tcc c_begin\nlong sl(const char *s, char **endptr, int b);\n#pragma tcc c_end\n",
    "member": Y + "struct pw { const char *c_api(char *) name; int uid; };\n",
    # C may say more const of a result than yasc: it only reads it
    "result_more_const_in_c": Y + "char *@(borrows(static), c_api(const char *)) k(void);\n",
    "same_c_api_twice": Y + DL + DL,
    # a callback's parameter: the C type of the callback, and so of the function
    "nested_param_c_redecl": Y + SCANDIR +
    "#pragma tcc c_begin\nint scandir(const char *, int (*)(const struct dirent **, const struct dirent **));\n"
    "#pragma tcc c_end\n",
    "nested_param_c_redecl_before": Y +
    "#pragma tcc c_begin\nstruct dirent;\nint scandir(const char *, int (*)(const struct dirent **, const struct dirent **));\n"
    "#pragma tcc c_end\n" + SCANDIR,
    # a yasc function saying the same c_api(...) fits the callback
    "nested_param_yasc_arg": Y + SCANDIR + ALPHASORT + "int u(void) { return scandir(\".\", alphasort); }\n",
    "nested_param_definition": Y + SCANDIR + "int scandir(char *p, int (*?c)(struct dirent *@(c_api(const struct dirent *)) *a,\n"
    "    struct dirent *@(c_api(const struct dirent *)) *b)) { return p && c ? 0 : 1; }\n",
}


@pytest.mark.parametrize("name", sorted(ACCEPTED))
def test_accepted(tmp_path, name):
    proc = _cc(tmp_path, ACCEPTED[name])
    assert proc.returncode == 0, proc.stderr


REJECTED = {
    "pointer_to_int": (Y + "void *@(borrows(static), c_api(int)) f(void);\n",
                       "c_api(int) cannot stand for 'const void *borrows(static)': a pointer and something that is not one"),
    "int_to_long": (Y + "int *@(borrows(static), c_api(long *)) g(void);\n",
                    "different types (c_api(...) may differ in const and volatile only)"),
    "char_to_int": (Y + "const char *@(borrows(static), c_api(int *)) h(void);\n",
                    "c_api(int *) cannot stand for 'const char *borrows(static)'"),
    "c_const_yasc_writes": (Y + "int k(inout char *c_api(const char *) p);\n",
                            "it is const for C callers, and the yasc declaration may write it"),
    "member_c_const": (Y + "struct pw { char *c_api(const char *) name; };\n",
                       "it is const for C callers, and the yasc declaration may write it"),
    "twice": (Y + "char *@(view, c_api(char *), c_api(char *)) m(void);\n", "c_api(...) twice in one declarator"),
    "redecl_other_c_api": (Y + "const char *@(borrows(static), c_api(char *)) d(void);\n"
                           "const char *@(borrows(static), c_api(const char *)) d(void);\n",
                           "'d' is declared again with another c_api(...)"),
    "c_redecl_not_the_c_type": (Y + DL + "#pragma tcc c_begin\nint *dlerror(void);\n#pragma tcc c_end\n",
                                "incompatible types for redefinition of 'dlerror'"),
    "function_pointer_other_type": (Y + DL + "#pragma tcc c_begin\nstruct ops { int *(*err)(void); };\n"
                                    "struct ops o = { dlerror };\n#pragma tcc c_end\n",
                                    "assignment from incompatible pointer type"),
    # a function pointer's result may say it (test_yasc_c_api_callback_result.py), its own '*' not
    "nested_declarator": (Y + "int (*c_api(int (*)(void)) fp)(void);\n",
                          "c_api(...) in a declarator in parentheses is not supported"),
    "nested_param_other_type": (Y + "int f(int (*?c)(int *@(c_api(long *)) *p));\n",
                                "different types (c_api(...) may differ in const and volatile only)"),
    # the C type stands for the callback: a C declaration without it is another function
    "nested_param_c_redecl_yasc_type": (Y + SCANDIR +
                                        "#pragma tcc c_begin\nint scandir(const char *, int (*)(struct dirent **, struct dirent **));\n"
                                        "#pragma tcc c_end\n", "incompatible types for redefinition of 'scandir'"),
}


@pytest.mark.parametrize("name", sorted(REJECTED))
def test_rejected(tmp_path, name):
    src, msg = REJECTED[name]
    proc = _cc(tmp_path, src)
    assert proc.returncode != 0
    assert msg in proc.stderr, proc.stderr


YASC_HEADER = """#pragma yasc
#include <sys/_attrs.h>
/* null when no error happened since the last call */
const char *?@(borrows(static), c_api(char *)) dlerror(void);
int execv(char *path, char *@(view, c_api(char * const)) argv[]);
long sl(char *s, out const char *@(borrows(s), c_api(char *)) *?endptr, int base);
extern const char *?@(view, c_api(char *)) gname;
struct pw {
  const char *c_api(char *) pw_name;
  int uid;
};
"""


def _header(tmp_path):
    (tmp_path / "yasc").mkdir(exist_ok=True)
    (tmp_path / "yasc" / "x.h").write_text(YASC_HEADER)
    proc = subprocess.run([str(TCC), "-yasc-c-header", str(tmp_path / "yasc" / "x.h"), "-o", str(tmp_path / "x.h")],
                          capture_output=True, text=True)
    assert proc.returncode == 0, proc.stderr
    return (tmp_path / "x.h").read_text()


def test_c_header(tmp_path):
    out = _header(tmp_path)
    assert "char *dlerror(void) __yl_c_api(0, const char *);" in out
    assert "int execv(const char *path, char * const argv[]) __yl_nonnull(1, 2) __yl_c_api(2, const char * const []);" in out
    assert "long sl(const char *s, char **endptr, int base) __yl_nonnull(1) __yl_c_api(2, const char * *);" in out
    assert "extern char *gname;" in out
    assert "char *pw_name __yl_view;" in out
    assert "c_api" not in out.replace("__yl_c_api", "")


def test_c_header_nested_param(tmp_path):
    """c_api(...) in a callback's parameter list: T in the C header, no __yl_c_api (C callers pass the
    callback, they do not call it)"""
    (tmp_path / "yasc").mkdir()
    (tmp_path / "yasc" / "x.h").write_text("#pragma yasc\n" + SCANDIR + ALPHASORT)
    proc = subprocess.run([str(TCC), "-yasc-c-header", str(tmp_path / "yasc" / "x.h"), "-o", str(tmp_path / "x.h")],
                          capture_output=True, text=True)
    assert proc.returncode == 0, proc.stderr
    out = " ".join(tmp_path.joinpath("x.h").read_text().split())
    assert ("int scandir(const char *path, int (*compar)(const struct dirent **a, const struct dirent **b))"
            in out), out
    assert "__yl_c_api" not in out.split("int scandir(")[1].split(";")[0], out
    assert "c_api(const" not in out, out
    # what the header says compiles as C, alphasort fitting the callback
    (tmp_path / "u.c").write_text('#define __yl_c_api(...)\n#define __yl_nonnull(...)\n#include "x.h"\n'
                                  'int u(void);\nint u(void) { return scandir(".", alphasort); }\n')
    proc = subprocess.run([str(TCC), "-Werror", "-I", str(tmp_path), "-c", str(tmp_path / "u.c"), "-o",
                           str(tmp_path / "u.o")], capture_output=True, text=True)
    assert proc.returncode == 0, proc.stderr


def test_c_header_declarator_list(tmp_path):
    (tmp_path / "yasc").mkdir()
    (tmp_path / "yasc" / "x.h").write_text("#pragma yasc\nextern char *view a, *@(view, c_api(char *)) b;\n")
    proc = subprocess.run([str(TCC), "-yasc-c-header", str(tmp_path / "yasc" / "x.h")], capture_output=True,
                          text=True)
    assert proc.returncode != 0
    assert "c_api(...) in a declarator list: declare it on its own" in proc.stderr


# regular C against what the yasc declarations say (the attribute as the written header has it)
C_DECLS = """#define A(n, ...) __attribute__((yasc_c_api(n, __VA_ARGS__)))
char *dlerror(void) A(0, const char *);
long sl(const char *s, char **endptr, int base) A(2, const char **);
char *strcpy(char *d, const char *s);
unsigned long strlen(const char *s);
int printf(const char *, ...);
void wr(char *p);
"""

BAD = {
    "direct": "void f(void) { dlerror()[0] = 'x'; }\n",
    "local_index": "void f(int i) { char *e = dlerror(); e[i] = 0; }\n",
    "local_deref": "void f(void) { char *e = dlerror(); *e = 0; }\n",
    "arithmetic": "void f(void) { char *e = dlerror(); char *p = e + 2; p[0] = 0; }\n",
    "out_argument": "void f(char *s) { char *end; sl(s, &end, 10); *end = 0; }\n",
    "to_writing_parameter": "void f(void) { wr(dlerror()); }\n",
    "to_builtin_strcpy": "void f(void) { char *e = dlerror(); strcpy(e, \"x\"); }\n",
}

MESSAGES = {
    "out_argument": "writing through what 'sl' stored through its argument 2: its yasc declaration says it is read-only",
    "to_writing_parameter": "the result of 'dlerror' goes to parameter 1 of 'wr', which may write through it",
    "to_builtin_strcpy": "the result of 'dlerror' goes to parameter 1 of 'strcpy', which may write through it",
}


@pytest.mark.parametrize("opt", ["-O0", "-O2"])
@pytest.mark.parametrize("name", sorted(BAD))
def test_c_caller_writes(tmp_path, name, opt):
    proc = _cc(tmp_path, C_DECLS + BAD[name], "-ccompat", opt)
    assert proc.returncode == 0, proc.stderr
    msg = MESSAGES.get(name, "writing through the result of 'dlerror': its yasc declaration says it is read-only")
    assert msg in proc.stderr, proc.stderr
    assert "-Wyasc-c-api" in proc.stderr or "warning:" in proc.stderr


GOOD = {
    "reads": "int f(void) { char *e = dlerror(); printf(\"%s\\n\", e); return (int)strlen(e) + e[0]; }\n",
    "reassigned": "void f(char *buf) { char *e = dlerror(); e = buf; e[0] = 0; }\n",
    "own_buffer": "void f(char *buf) { char *e = buf; e[0] = 0; wr(e); }\n",
}


@pytest.mark.parametrize("opt", ["-O0", "-O2"])
@pytest.mark.parametrize("name", sorted(GOOD))
def test_c_caller_quiet(tmp_path, name, opt):
    proc = _cc(tmp_path, C_DECLS + GOOD[name], "-ccompat", opt)
    assert proc.returncode == 0, proc.stderr
    assert "yasc declaration" not in proc.stderr, proc.stderr


def test_c_caller_warning_off(tmp_path):
    proc = _cc(tmp_path, C_DECLS + BAD["direct"], "-ccompat", "-Wno-yasc-c-api")
    assert proc.returncode == 0, proc.stderr
    assert "yasc declaration" not in proc.stderr, proc.stderr


def test_written_header_and_c_caller(tmp_path):
    """The header -yasc-c-header writes, read by a C unit: the warning comes from it."""
    _header(tmp_path)
    (tmp_path / "sys").mkdir()
    (tmp_path / "sys" / "_attrs.h").write_text(
        "#if defined(__TINYC__) && __has_attribute(__yasc_c_api__)\n"
        "#define __yl_c_api(n, ...) __attribute__((__yasc_c_api__(n, __VA_ARGS__)))\n"
        "#else\n#define __yl_c_api(n, ...)\n#endif\n#define __yl_view\n#define __yl_nonnull(...)\n")
    src = '#include "x.h"\nvoid f(void) { char *e = dlerror(); if (e) e[0] = 0; }\n'
    proc = _cc(tmp_path, src, "-ccompat", "-I", str(tmp_path))
    assert proc.returncode == 0, proc.stderr
    assert "writing through the result of 'dlerror'" in proc.stderr, proc.stderr
    # a yasc unit reads the yasc header itself: const, and no warning
    ysrc = '#pragma yasc\n#include "x.h"\nint g(void) { const char *?e = dlerror(); return e ? *e : 0; }\n'
    proc = _cc(tmp_path, ysrc, "-I", str(tmp_path), name="y.c")
    assert proc.returncode == 0, proc.stderr
