"""Driver and linker faults: valid command lines and scripts that failed or crashed."""

import subprocess

import pytest

from conftest import _find_compiler

LINK = ["-nostdlib", "-nodefaultlibs", "-static", "-Wl,-oformat=elf32-littlearm", "-Wl,-e,_start"]
MAIN = "int add4(int);\nint _start(void) { return add4(38); }\n"
LIB = "int add4(int x) { return x + 4; }\n"


@pytest.fixture
def tcc(request):
    return str(_find_compiler(request.config.getoption("--compiler")).resolve())


def run(tmp_path, tcc, *args):
    return subprocess.run([tcc, *args], capture_output=True, text=True, cwd=tmp_path)


def objects(tmp_path, tcc):
    (tmp_path / "main.c").write_text(MAIN)
    (tmp_path / "lib.c").write_text(LIB)
    for name in ("main", "lib"):
        r = run(tmp_path, tcc, "-c", name + ".c", "-o", name + ".o")
        assert r.returncode == 0, r.stderr


def test_script_with_a_quoted_file_name(tcc, tmp_path):
    objects(tmp_path, tcc)
    (tmp_path / "s.ld").write_text(f'INPUT ( "{tmp_path}/lib.o" )\n')
    r = run(tmp_path, tcc, *LINK, "main.o", "s.ld", "-o", "t.elf")
    assert r.returncode == 0, r.stderr


def test_script_with_a_relative_file_name(tcc, tmp_path):
    objects(tmp_path, tcc)
    (tmp_path / "s.ld").write_text("INPUT(lib.o)\n")
    r = run(tmp_path, tcc, *LINK, "main.o", "s.ld", "-o", "t.elf")
    assert r.returncode == 0, r.stderr


def test_script_that_names_a_script(tcc, tmp_path):
    objects(tmp_path, tcc)
    (tmp_path / "empty.ld").write_text("/* nothing */\n")
    (tmp_path / "s.ld").write_text(f"INPUT ( {tmp_path}/empty.ld {tmp_path}/lib.o )\n")
    r = run(tmp_path, tcc, *LINK, "main.o", "s.ld", "-o", "t.elf")
    assert r.returncode == 0, r.stderr


def test_wl_option_argument_in_the_next_wl(tcc, tmp_path):
    objects(tmp_path, tcc)
    r = run(tmp_path, tcc, *LINK, "-Wl,--start-group,-soname", "-Wl,libx.so", "-Wl,--end-group", "main.o", "lib.o",
            "-o", "t.elf")
    assert r.returncode == 0, r.stderr


@pytest.mark.parametrize("args,su", [(["-c", "main.c", "-o", "q.o"], "q.su"),
                                     ([*LINK, "main.c", "lib.c", "-o", "t.elf"], "t.su")])
def test_unwritable_stack_usage_file_is_an_error(tcc, tmp_path, args, su):
    objects(tmp_path, tcc)
    for name in (su, "main.su", "t.su", "q.su"):
        (tmp_path / name).mkdir(exist_ok=True)
    r = run(tmp_path, tcc, "-fstack-usage", *args)
    assert r.returncode == 1, (r.returncode, r.stderr)
    assert "could not" in r.stderr, r.stderr


def test_a_second_unit_does_not_inherit_the_borrow_tables(tcc, tmp_path):
    a = ["#pragma yasc"] + [f"struct s{i} borrows(text) {{ const char *borrows(text) pos; int n; }};" for i in range(2000)]
    b = ["#pragma yasc"] + [f"struct u{i} {{ int x0, x1, x2, x3, x4, x5; }} v{i};" for i in range(600)]
    (tmp_path / "a.c").write_text("\n".join(a) + "\n")
    (tmp_path / "b.c").write_text("\n".join(b) + "\nint main(void) { return 0; }\n")
    r = run(tmp_path, tcc, "-fsyntax-only", "a.c", "b.c")
    assert r.returncode == 0 and "error:" not in r.stderr, r.stderr[:2000]
