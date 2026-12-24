"""Driver and predefine fixes.

- -Wno-error=x before -Wx=N keeps x a warning under -Werror (set_level_flag /
  set_limit_flag dropped the "not an error" bit);
- `#pragma comment(option, "@listfile ...")` freed the driver's argv copy;
- __ARM_FEATURE_DSP / SIMD32 follow the core of -mcpu when there is no -march;
- numeric predefines keep their spelling: stringizing __FLT_MAX__ is its text.
"""

import os
import subprocess

import pytest

from conftest import _find_compiler


@pytest.fixture
def tcc(request):
    return str(_find_compiler(request.config.getoption("--compiler")).resolve())


def run(tcc, args, source, tmp_path, name="t.c"):
    src = tmp_path / name
    src.write_text(source)
    return subprocess.run([tcc, "-ccompat", *args, str(src)], capture_output=True, text=True, cwd=tmp_path)


OOB = "int f(int k) { int a[2] = {1, 2}; int i = k ? 5 : 6; return a[i]; }\nint main(void) { return f(1); }\n"


def test_wno_error_before_level_flag_stays_a_warning(tcc, tmp_path):
    r = run(tcc, ["-O1", "-c", "-Wno-error=array-bounds", "-Warray-bounds=2", "-Werror", "-o", "t.o"], OOB, tmp_path)
    assert r.returncode == 0, r.stderr
    assert "array subscript" in r.stderr, r.stderr


def test_werror_alone_still_an_error(tcc, tmp_path):
    r = run(tcc, ["-O1", "-c", "-Warray-bounds=2", "-Werror", "-o", "t.o"], OOB, tmp_path)
    assert r.returncode != 0, r.stderr


def test_limit_flag_keeps_wno_error(tcc, tmp_path):
    src = "int f(int n) { char b[64]; b[n] = 1; return b[0]; }\nint main(void) { return f(1); }\n"
    r = run(tcc, ["-c", "-Wno-error=stack-usage", "-Wstack-usage=8", "-Werror", "-o", "t.o"], src, tmp_path)
    assert r.returncode == 0, r.stderr


def test_pragma_option_listfile_does_not_free_argv_twice(tcc, tmp_path):
    src = '#pragma comment(option, "@/dev/null -Wall")\nint f(int x) { return x + 1; }\nint main(void) { return f(1); }\n'
    r = run(tcc, ["-c", "-o", "t.o"], src, tmp_path)
    assert r.returncode == 0, r.stderr


@pytest.mark.parametrize("cpu,dsp", [("cortex-m3", False), ("cortex-m0", False), ("cortex-m23", False),
                                     ("cortex-m33", True), ("cortex-m4", True)])
def test_dsp_predefines_follow_mcpu(tcc, tmp_path, cpu, dsp):
    r = subprocess.run([tcc, f"-mcpu={cpu}", "-dM", "-E", "-"], input="", capture_output=True, text=True)
    assert r.returncode == 0, r.stderr
    assert ("__ARM_FEATURE_DSP 1" in r.stdout) == dsp, r.stdout
    assert ("__ARM_FEATURE_SIMD32 1" in r.stdout) == dsp, r.stdout


def test_march_wins_over_mcpu_for_dsp(tcc):
    r = subprocess.run([tcc, "-mcpu=cortex-m33", "-march=armv7-m", "-dM", "-E", "-"], input="", capture_output=True,
                       text=True)
    assert "__ARM_FEATURE_DSP" not in r.stdout, r.stdout


def test_numeric_predefine_stringizes_to_its_text(tcc, tmp_path):
    src = "#define STR(x) #x\n#define XSTR(x) STR(x)\nconst char *s = XSTR(__FLT_MAX__);\n"
    r = subprocess.run([tcc, "-ccompat", "-E", "-"], input=src, capture_output=True, text=True)
    assert "<float>" not in r.stdout and "<double>" not in r.stdout, r.stdout
    assert "3.40282" in r.stdout, r.stdout


@pytest.mark.parametrize("option", ["-b", "-g", "-E", "-c", "-shared", "-r"])
def test_pragma_option_refuses_what_changes_how_the_file_is_compiled(tcc, tmp_path, option):
    """-b and -g need state made before the file is read (a segfault at the first global / at the end of the
    file); -E and friends switched the action in the middle (exit 0, no output)."""
    src = f'#pragma comment(option, "{option}")\nint g = 3;\nconst char *s = "x";\nint main(void) {{ return g; }}\n'
    r = run(tcc, ["-c", "-o", "t.o"], src, tmp_path)
    assert r.returncode == 1, (r.returncode, r.stderr)
    assert "#pragma comment(option)" in r.stderr, r.stderr


def test_pragma_option_still_takes_ordinary_options(tcc, tmp_path):
    src = '#pragma comment(option, "-Wall -O1")\nint main(void) { return 0; }\n'
    r = run(tcc, ["-c", "-o", "t.o"], src, tmp_path)
    assert r.returncode == 0, r.stderr


def test_pragma_option_mfpu_reaches_the_assembler(tcc, tmp_path):
    body = ('unsigned f(unsigned b);\nunsigned f(unsigned b)\n{\n  unsigned r;\n'
            '  __asm__("vmov s0, %1\\n\\tvmov %0, s0" : "=r"(r) : "r"(b) : "s0");\n  return r;\n}\n')
    r = run(tcc, ["-c", "-mfpu=none", "-o", "t.o"], body, tmp_path)
    assert r.returncode != 0 and "vfp_sp" in r.stderr, r.stderr
    r = run(tcc, ["-c", "-mfpu=none", "-o", "t.o"], '#pragma comment(option, "-mfpu=fpv5-sp-d16")\n' + body, tmp_path)
    assert r.returncode == 0, r.stderr


def test_pragma_option_mfpu_saves_the_clobbered_vfp_registers(tcc, tmp_path):
    src = ('#pragma comment(option, "-mfloat-abi=hard -mfpu=fpv5-sp-d16")\nvoid f(void);\n'
           'void f(void) { __asm__ volatile("vmov s16, %0" : : "r"(0) : "s16"); }\n')
    r = run(tcc, ["-c", "-mfpu=none", "-o", "t.o"], src, tmp_path)
    assert r.returncode == 0, r.stderr
    asm = subprocess.run(["arm-none-eabi-objdump", "-d", str(tmp_path / "t.o")], capture_output=True, text=True).stdout
    assert "vpush\t{s16}" in asm and "vpop\t{s16}" in asm, asm


def test_output_to_a_pipe_leaves_the_pipe(tcc, tmp_path):
    """the output is unlinked before it is written: run as root, `-o /dev/null` removed the device"""
    pipe = tmp_path / "out"
    os.mkfifo(pipe)
    fd = os.open(pipe, os.O_RDWR | os.O_NONBLOCK)
    try:
        r = run(tcc, ["-c", "-o", str(pipe)], "int f(int x) { return x + 1; }\n", tmp_path)
        assert r.returncode == 0, r.stderr
        assert pipe.is_fifo()
        assert os.read(fd, 4) == b"\x7fELF"
    finally:
        os.close(fd)
