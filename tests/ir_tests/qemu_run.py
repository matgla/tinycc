"""
QEMU test runner and compiler profiling utilities.

This module provides:
- Compilation of test cases using TinyCC or GCC
- QEMU execution of compiled binaries
- Profiling support (heaptrack, callgrind, GNU time, perf, xctrace)
- Binary size reporting via arm-none-eabi-size

Usage for testing:
    from qemu_run import run_test
    sut, logs = run_test("test.c", "mps2-an505")

Usage for profiling:
    from qemu_run import compile_testcase, CompileConfig, ProfileConfig
    config = CompileConfig(profiler=ProfileConfig(tool="heaptrack", output_dir=Path("./profile")))
    result = compile_testcase(["test.c"], "mps2-an505", config=config)
"""

import os
import pexpect
import re
import select
import shlex
import shutil
import sys
import tempfile
import time
import subprocess
from dataclasses import dataclass, field
from pathlib import Path
from typing import Optional

CURRENT_DIR = Path(__file__).parent

from tcc_target import IS_X86_64, TARGET_COMPILER, TARGET_RUNTIME, X86_64_FLAGS
DEBUGINFOD_URLS = "https://debuginfod.archlinux.org"
DEFAULT_PERF_FREQUENCY = 999

was_cleaned = False


# ---------------------------------------------------------------------------
# Builds without a make process per test.
#
# The QEMU Makefile stays the one definition of how a test image is built, but
# running it once per test cost ~12 ms of `$(shell arm-none-eabi-gcc -print-...)`
# evaluation and a fresh boot.S assembly (each test has its own OUTPUT dir) on
# top of a ~3 ms compile -- most of the build time of the suite.  So the first
# build of every configuration still runs make for real (which also brings the
# bare-metal libtcc1/softfp archives up to date), and then asks `make -n` what
# it would run, with placeholders for the per-test variables.  Later builds of
# that configuration run those command lines directly, with boot.o assembled
# once per distinct command.  TCC_IRTEST_DIRECT_BUILD=0 always runs make.
# ---------------------------------------------------------------------------
_PER_TEST_VARS = ("OUTPUT", "TEST_FILES", "TARGET", "EXTRA_CFLAGS", "EXTRA_OBJS")
_T_OUT = "/nonexistent-tcc-template-output"
_T_CFLAGS = "__TCC_TEMPLATE_EXTRA_CFLAGS__"
_T_OBJS = "__TCC_TEMPLATE_EXTRA_OBJS__"
_T_TARGET = _T_OUT + "/__tcc_template_target__.elf"
_build_templates = {}  # key -> (boot_line, link_line) or None (always run make)
_boot_objs = {}  # substituted boot command -> path of its boot.o
_scratch_dir = None
_makefile_vars = {}


def _scratch():
    global _scratch_dir
    if _scratch_dir is None:
        _scratch_dir = Path(tempfile.mkdtemp(prefix="tcc_irtest_build_"))
        import atexit
        atexit.register(shutil.rmtree, _scratch_dir, True)
    return _scratch_dir


def _make_env_key(make_dir):
    """The environment variables the Makefile could read (`?=` defaults etc.)."""
    names = _makefile_vars.get(make_dir)
    if names is None:
        try:
            text = (Path(make_dir) / "Makefile").read_text()
        except OSError:
            text = ""
        names = _makefile_vars[make_dir] = sorted(set(re.findall(r"\b[A-Z][A-Z0-9_]+\b", text)))
    return tuple((n, os.environ[n]) for n in names if n in os.environ)


def _split_make_command(make_command):
    """(the command without the per-test variables, their values)."""
    base, values = [], {}
    for arg in make_command:
        name, eq, value = arg.partition("=")
        if eq and name in _PER_TEST_VARS:
            values[name] = value
        else:
            base.append(arg)
    return base, values


def _derive_template(base):
    src = _scratch() / "__tcc_template_src__.c"
    if not src.exists():
        src.write_text("int main(void) { return 0; }\n")
    cmd = base + [f"OUTPUT={_T_OUT}", f"TEST_FILES={src}", f"TARGET={_T_TARGET}",
                  f"EXTRA_CFLAGS={_T_CFLAGS}", f"EXTRA_OBJS={_T_OBJS}", "-n", "--no-print-directory"]
    res = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, timeout=60)
    if res.returncode != 0:
        return None
    lines = [l for l in res.stdout.splitlines() if l.strip() and not l.lstrip().startswith("echo ")]
    # Exactly: make the output dir, assemble boot.S, link.  Anything else (an
    # archive out of date, a rule this code does not know) -> keep running make.
    if len(lines) != 3 or not lines[0].startswith("mkdir"):
        return None
    boot, link = lines[1], lines[2]
    if "boot.S" not in boot or f"{_T_OUT}/boot.o" not in boot or str(src) not in link \
            or f"-o {_T_TARGET}" not in link or f"{_T_OUT}/boot.o" not in link:
        return None
    # The output dir must not show up anywhere the substitution would miss.
    if _T_OUT in link.replace(_T_TARGET, "").replace(f"{_T_OUT}/boot.o", "") \
            or _T_OUT in boot.replace(f"{_T_OUT}/boot.o", ""):
        return None
    return boot, link.replace(str(src), "__TCC_TEMPLATE_TEST_FILES__")


def _subst(line, values):
    return (line.replace("__TCC_TEMPLATE_TEST_FILES__", values.get("TEST_FILES", ""))
                .replace(_T_TARGET, values["TARGET"])
                .replace(_T_CFLAGS, values.get("EXTRA_CFLAGS", ""))
                .replace(_T_OBJS, values.get("EXTRA_OBJS", "")))


class _BuildResult:
    def __init__(self, returncode, stdout, stderr):
        self.returncode, self.stdout, self.stderr = returncode, stdout, stderr


# Shell syntax a build line may use; `VAR=value cmd` too (an = elsewhere is an
# option's: -mcpu=cortex-m33).
_SHELL_CHARS = re.compile(r"[|&;<>()$`\\*?\[\]#~%{}!\n]|^\s*[A-Za-z_][A-Za-z0-9_]*=")


def _run_lines(lines, timeout):
    out, err = b"", b""
    deadline = None if timeout is None else time.monotonic() + timeout
    for line in lines:
        left = None if deadline is None else max(0.1, deadline - time.monotonic())
        # Without shell syntax, exec the command itself: a /bin/sh per build was
        # one more exec for each of ~10 000 builds a run.
        argv = shlex.split(line) if not _SHELL_CHARS.search(line) else ["/bin/sh", "-c", line]
        r = subprocess.run(argv, stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=left)
        out += r.stdout
        err += r.stderr
        if r.returncode != 0:
            return _BuildResult(r.returncode, out, err)
    return _BuildResult(0, out, err)


def _build(make_command, timeout):
    """What `subprocess.run(make_command)` did, without make where possible."""
    make_dir = make_command[make_command.index("-C") + 1] if "-C" in make_command else None
    base, values = _split_make_command(make_command)
    direct = os.environ.get("TCC_IRTEST_DIRECT_BUILD", "1") != "0" and make_dir is not None \
        and "TARGET" in values and "OUTPUT" in values \
        and not any(a.startswith("CC_WRAPPER=") for a in base) \
        and not any(Path(f).resolve().parent == Path(make_dir).resolve()
                    for f in values.get("TEST_FILES", "").split())
    if not direct:
        return subprocess.run(make_command, stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=timeout)
    key = (tuple(base), _make_env_key(make_dir))
    if key not in _build_templates:
        # The first build of this configuration: make, for real.
        res = subprocess.run(make_command, stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=timeout)
        if res.returncode == 0:
            _build_templates[key] = _derive_template(base)
        return res
    template = _build_templates[key]
    if template is None:
        return subprocess.run(make_command, stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=timeout)
    boot_t, link_t = template
    Path(values["OUTPUT"]).mkdir(parents=True, exist_ok=True)
    boot_cmd = _subst(boot_t, values)
    boot_obj = _boot_objs.get(boot_cmd)
    if boot_obj is None or not boot_obj.exists():
        boot_obj = _scratch() / f"boot_{len(_boot_objs)}.o"
        res = _run_lines([boot_cmd.replace(f"{_T_OUT}/boot.o", str(boot_obj))], timeout)
        if res.returncode != 0:
            return res
        _boot_objs[boot_cmd] = boot_obj
    link = _subst(link_t, values).replace(f"{_T_OUT}/boot.o", str(boot_obj))
    return _run_lines([link], timeout)


_TOOLCHAIN_CHECKED = {}


def _check_toolchain(compiler):
    """Return an actionable message if the cross toolchain can't run this test.

    `make test-ir` depends on `cross`, so it always has a compiler and the
    runtime archives.  A bare `run.py` does not, and the two ways it goes wrong
    are both silent enough to look like codegen bugs:

      * build_rootfs.sh leaves the tree-root armv8m-tcc as the *ARM* stage-2
        binary (the host cross moves to bin/), so make execs an ARM YAFF file
        and reports "Exec format error" 30 lines below the failure it prints;
      * armv8m-libtcc1.a / lib/fp/*.a are only built by `make cross`, and
        without them the link fails with "library not found" for a library
        nobody expects to be missing.

    Result is cached per compiler path: compile_testcase runs thousands of
    times per suite and this execs the compiler.
    """
    key = str(compiler)
    if key in _TOOLCHAIN_CHECKED:
        return _TOOLCHAIN_CHECKED[key]

    tcc_root = (CURRENT_DIR / "../..").resolve()
    if IS_X86_64:
        hint = f"build it with:  cd {tcc_root} && make x86_64-tcc && make -C lib CROSS_TARGET=x86_64"
        problem = None
        if not Path(compiler).exists():
            problem = f"compiler not found: {compiler}"
        elif not TARGET_RUNTIME.exists():
            problem = f"missing runtime library: {TARGET_RUNTIME}"
        _TOOLCHAIN_CHECKED[key] = f"{problem}\n{hint}" if problem else None
        return _TOOLCHAIN_CHECKED[key]
    hint = f"build it with:  cd {tcc_root} && make cross"
    problem = None

    path = Path(compiler)
    if not path.exists():
        problem = f"compiler not found: {path}"
    else:
        try:
            proc = subprocess.run(
                [str(path), "-v"],
                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=30,
                env={**os.environ, "ASAN_OPTIONS": "detect_leaks=0"},
            )
            if proc.returncode != 0:
                problem = (f"{path} exited {proc.returncode} on -v: "
                           f"{proc.stdout.decode('utf-8', 'replace').strip()}")
        except OSError as exc:
            problem = (f"{path} is not executable on this host ({exc}).  "
                       f"build_rootfs.sh leaves the on-device ARM compiler here "
                       f"and puts the host cross in bin/")
        except subprocess.TimeoutExpired:
            problem = f"{path} did not respond to -v within 30s"

    if problem is None:
        missing = [str(p) for p in (tcc_root / "armv8m-libtcc1.a",) if not p.exists()]
        if not list((tcc_root / "lib" / "fp").glob("*.a")):
            missing.append(str(tcc_root / "lib/fp/*.a"))
        if missing:
            problem = "missing runtime libraries: " + ", ".join(missing)

    _TOOLCHAIN_CHECKED[key] = f"{problem}\n{hint}" if problem else None
    return _TOOLCHAIN_CHECKED[key]


def _detect_asan():
    """Check if the compiler was built with AddressSanitizer by inspecting config.mak."""
    config_mak = CURRENT_DIR / "../../config.mak"
    try:
        text = config_mak.read_text()
        return "CONFIG_asan=yes" in text
    except OSError:
        return False


ASAN_ENABLED = _detect_asan()
ASAN_TIMEOUT_MULTIPLIER = 3 if ASAN_ENABLED else 1


def _detect_valgrind():
    """Check if CC_WRAPPER contains valgrind (set by make VALGRIND=1)."""
    return "valgrind" in os.environ.get("CC_WRAPPER", "")


VALGRIND_ENABLED = _detect_valgrind()
VALGRIND_TIMEOUT_MULTIPLIER = 10 if VALGRIND_ENABLED else 1

# Float ABI the whole suite builds and links with.  Set TCC_FLOAT_ABI=hard (or
# softfp) to re-run the tests against the matching libc/libm/libgcc — the ABI has
# to be chosen at link time, not per translation unit.  Defaults to soft, which
# keeps the standard `make test` output unchanged.
VALID_FLOAT_ABIS = ("soft", "softfp", "hard")
DEFAULT_FLOAT_ABI = os.environ.get("TCC_FLOAT_ABI", "soft")
DEFAULT_FPU = os.environ.get("TCC_FPU", "fpv5-sp-d16")
if DEFAULT_FLOAT_ABI not in VALID_FLOAT_ABIS:
    raise SystemExit(f"TCC_FLOAT_ABI={DEFAULT_FLOAT_ABI!r} invalid; want one of {VALID_FLOAT_ABIS}")


def _normalize_newlines(data: bytes) -> str:
    """Decode guest output; CRLF/CR become LF for more predictable matching."""
    return data.decode("utf-8", errors="replace").replace("\r\n", "\n").replace("\r", "\n")


class SubprocessSUT:
    """Minimal pexpect-like interface for reading QEMU output without PTYs.

    This avoids forkpty()-related warnings and potential flakiness in
    multi-threaded test runners.

    QEMU writes to an unlinked regular file, never to a pipe: -nographic makes
    stdout O_NONBLOCK, stderr shares that open file, and a semihosting write to a
    full pipe is dropped while the guest carries on and exits 0.  A pipe can be
    8 KB and refuse to grow once the user passes fs.pipe-user-pages-soft.
    """

    _POLL_MIN_S = 0.001
    _POLL_MAX_S = 0.016

    def __init__(self, command: str):
        argv = shlex.split(command)
        with tempfile.NamedTemporaryFile(prefix="qemu_output_") as out:
            self._output = open(out.name, "rb", buffering=0)
            self._proc = subprocess.Popen(
                argv,
                stdin=subprocess.DEVNULL,
                stdout=out,
                stderr=subprocess.STDOUT,
                bufsize=0,
            )
        self._buffer = ""
        self.match = None
        self.exitstatus = None
        self.logfile = None
        # Readable once the process has exited (Linux): the idle wait below
        # ends then, instead of sleeping out its back-off step.  Most guests
        # print and exit within one step, so a plain sleep overshot the exit by
        # ~30 ms per test -- more than QEMU's own run time.
        try:
            self._pidfd = os.pidfd_open(self._proc.pid)
        except (AttributeError, OSError):
            self._pidfd = None

    def _idle_wait(self, seconds):
        if self._pidfd is not None:
            select.select([self._pidfd], [], [], seconds)
        else:
            time.sleep(seconds)

    def setwinsize(self, *_args, **_kwargs):
        # No PTY; nothing to do.
        return

    def _append_output(self, data: bytes):
        if not data:
            return
        if self.logfile is not None:
            try:
                self.logfile.write(data)
                self.logfile.flush()
            except Exception:
                # Best-effort logging; don't break tests due to logging.
                pass
        self._buffer += _normalize_newlines(data)
        # Keep buffer bounded (large enough for regex searching and debugging).
        if len(self._buffer) > 256_000:
            self._buffer = self._buffer[-128_000:]

    def expect(self, pattern, timeout: int = 1):
        if isinstance(pattern, (bytes, bytearray)):
            pattern = pattern.decode("utf-8", errors="replace")
        regex = pattern if hasattr(pattern, "search") else re.compile(pattern)

        deadline = time.monotonic() + float(timeout)
        idle = self._POLL_MIN_S
        while True:
            m = regex.search(self._buffer)
            if m is not None:
                self.match = m
                # Consume up to and including the match (pexpect semantics):
                # otherwise a subsequent expect() re-matches stale buffer
                # content, which false-fails structured multi-line output.
                self._buffer = self._buffer[m.end():]
                return m

            # Checked before the read: an empty read after an exit means the end.
            exited = self._proc.poll() is not None
            chunk = self._output.read(4096)
            if chunk:
                self._append_output(chunk)
                idle = self._POLL_MIN_S
            elif exited:
                # A last line printed without a newline still ends here.
                if self._buffer and not self._buffer.endswith("\n"):
                    self._buffer += "\n"
                m = regex.search(self._buffer)
                if m is not None:
                    self.match = m
                    self._buffer = self._buffer[m.end():]
                    return m
                raise TimeoutError(f"Pattern not found before process exit: {pattern!r}")

            # The output of an exited process is finite; only a live one times out.
            if exited:
                continue
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                raise TimeoutError(f"Timeout waiting for pattern: {pattern!r}")
            if not chunk:
                self._idle_wait(min(idle, remaining))
                idle = min(idle * 2, self._POLL_MAX_S)

    def read_remaining(self) -> str:
        """Return all output expect() has not consumed, LF-normalised."""
        data = self._output.read()
        text = self._buffer + _normalize_newlines(data or b"")
        self._buffer = ""
        return text

    def wait(self, timeout: Optional[int] = None):
        rc = self._proc.wait(timeout=timeout)
        self.exitstatus = rc
        return rc

    def close(self):
        """Close the process and set exitstatus."""
        if self._proc.poll() is None:
            # Process still running, wait for it
            try:
                self._proc.wait(timeout=1)
            except subprocess.TimeoutExpired:
                # Force kill if not responding
                self._proc.terminate()
                try:
                    self._proc.wait(timeout=1)
                except subprocess.TimeoutExpired:
                    self._proc.kill()
                    self._proc.wait()
        # Set exitstatus from return code
        rc = self._proc.returncode
        self.exitstatus = rc if rc is not None else -1
        self._output.close()
        if self._pidfd is not None:
            os.close(self._pidfd)
            self._pidfd = None


@dataclass
class ProfileConfig:
    """Configuration for compiler profiling."""
    tool: str = "none"  # "none", "heaptrack", "callgrind", "time", "perf", "xctrace"
    output_dir: Optional[Path] = None
    output_prefix: str = ""  # prefix for output files (e.g., test name)
    perf_frequency: int = DEFAULT_PERF_FREQUENCY  # sampling frequency for perf (Hz)
    measure_memory: bool = True  # For perf: also capture memory usage via /usr/bin/time
    perf_postprocess: bool = True  # For perf: parse samples and generate flamegraph after recording

    def get_wrapper_cmd(self) -> str:
        """Get the CC_WRAPPER command for make."""
        if self.tool == "none" or self.output_dir is None:
            return ""

        if self.tool == "heaptrack":
            if sys.platform == "darwin":
                raise RuntimeError("heaptrack is not available on macOS; use --profiler time")
            out_file = self.output_dir / f"heaptrack_{self.output_prefix}"
            return f"heaptrack --record-only -o {out_file}"
        elif self.tool == "callgrind":
            if sys.platform == "darwin":
                raise RuntimeError("callgrind profiling is not available on macOS; use --profiler xctrace or time")
            out_file = self.output_dir / f"callgrind_{self.output_prefix}.out"
            return (
                "env "
                'DEBUGINFOD_URLS="https://debuginfod.archlinux.org" '
                "VALGRIND_DEBUGINFOD=1 "
                f"valgrind --tool=callgrind --dump-instr=yes --callgrind-out-file={out_file}"
            )
        elif self.tool == "time":
            out_file = self.output_dir / f"time_{self.output_prefix}.txt"
            if sys.platform == "darwin":
                timewrap = CURRENT_DIR / "timewrap.py"
                return f"{sys.executable} {timewrap} -a -o {out_file} --"
            return f"/usr/bin/time -v -a -o {out_file}"
        elif self.tool == "perf":
            if sys.platform == "darwin":
                raise RuntimeError("perf profiling is Linux-only; use --profiler time on macOS")
            perf_file = self.output_dir / f"perf_{self.output_prefix}.data"
            if self.measure_memory:
                # Wrap perf with time to get memory metrics too
                time_file = self.output_dir / f"time_{self.output_prefix}.txt"
                return (
                    "env "
                    f'DEBUGINFOD_URLS="{DEBUGINFOD_URLS}" '
                    f"/usr/bin/time -v -a -o {time_file} perf record -F {self.perf_frequency} -g --call-graph dwarf -o {perf_file}"
                )
            else:
                return (
                    "env "
                    f'DEBUGINFOD_URLS="{DEBUGINFOD_URLS}" '
                    f"perf record -F {self.perf_frequency} -g --call-graph dwarf -o {perf_file}"
                )
        elif self.tool == "xctrace":
            if sys.platform != "darwin":
                raise RuntimeError("xctrace profiling is macOS-only")
            # Ensure xctrace is available (usually requires full Xcode).
            probe = subprocess.run(
                ["xcrun", "-f", "xctrace"],
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                text=True,
            )
            if probe.returncode != 0:
                raise RuntimeError(
                    "xctrace not found. Install Xcode (not just Command Line Tools), open it once, "
                    "accept the license, then run: sudo xcode-select -s /Applications/Xcode.app/Contents/Developer"
                )
            trace_file = self.output_dir / f"xctrace_{self.output_prefix}.trace"
            # Note: `xctrace` is provided by Xcode Command Line Tools.
            # We keep it minimal and record an Allocations trace for the compiler invocation.
            return f"xcrun xctrace record --template Allocations --output {trace_file} --launch --"
        else:
            return ""


@dataclass
class CompileConfig:
    """Configuration for compilation."""
    compiler: Optional[Path] = None  # None = use default armv8m-tcc
    extra_cflags: str = ""
    dump_ir: bool = False  # Pass -dump-ir to the compiler (TinyCC only)
    two_phase: bool = False  # Use two-phase compilation (reduces memory)
    defines: Optional[list] = None  # List of defines, e.g. ["FOO", "BAR=1"]
    profiler: Optional[ProfileConfig] = None
    clean_before_build: bool = True
    output_dir: Optional[Path] = None  # None = use default build dir
    output_prefix: str = ""  # Prefix to add to output filename (e.g. "O0_")
    output_suffix: str = ""  # Suffix to add to output filename (e.g. "_tag")
    timeout: int = 60 * ASAN_TIMEOUT_MULTIPLIER * VALGRIND_TIMEOUT_MULTIPLIER  # Timeout in seconds for compilation (0 = no timeout)
    # Float ABI to compile AND link with ("soft", "softfp", "hard").  This picks
    # the matching libc/libm/libgcc, so it cannot be passed as a plain cflag:
    # a hard-float caller linked against soft-float libm would pass float
    # arguments in s0-s15 and have them read from GPRs.  None = harness default
    # (TCC_FLOAT_ABI env var, else the Makefile's own default of soft).
    float_abi: Optional[str] = None
    fpu: Optional[str] = None
    extra_objs: Optional[list] = None  # prebuilt objects linked in (e.g. gcc-built, for ABI interop)
    ccompat: bool = True  # False: tcc's safe default (yasc, strict lifetimes) instead of -ccompat

    def __post_init__(self):
        if self.compiler is None:
            self.compiler = TARGET_COMPILER


@dataclass
class CompileResult:
    """Result of a compilation."""
    success: bool
    elf_file: Path
    output_lines: list
    # Profiling metrics (populated if profiler was used)
    compile_time_s: float = 0.0
    user_time_s: float = 0.0
    sys_time_s: float = 0.0
    max_rss_kb: int = 0
    heap_peak_kb: int = 0
    heap_allocations: int = 0
    heap_temporary_allocs: int = 0
    callgrind_event: str = ""
    callgrind_summary: int = 0
    profile_file: str = ""
    flamegraph_file: str = ""  # SVG flamegraph (for perf profiling)
    perf_samples: int = 0  # Number of perf samples collected
    # Binary size metrics
    text_size: int = 0
    data_size: int = 0
    bss_size: int = 0
    total_size: int = 0
    error: str = ""
    make_command: list = None  # The make command that was executed
    pch_ignored: bool = False
    pch_warning: str = ""


def _as_file_list(test_file):
    if isinstance(test_file, (list, tuple)):
        return list(test_file)
    return [test_file]


def _primary_file(test_file):
    files = _as_file_list(test_file)
    if not files:
        raise ValueError("test_file list is empty")
    return files[0]


def get_test_output_file(test_name, output_dir=None, prefix="", suffix=""):
    primary = _primary_file(test_name)
    if output_dir is None:
        output_dir = CURRENT_DIR / "build"
    return output_dir / f"{prefix}{Path(primary).stem}{suffix}.elf"


def build_make_command(test_file, machine, compiler, output_dir=None, cflags=None, defines=None, cc_wrapper=None, two_phase=False, output_prefix="", output_suffix="", float_abi=None, fpu=None, extra_objs=None, ccompat=True):
    """Build the make command for compiling a test case."""
    make_dir = CURRENT_DIR / 'qemu' / machine
    test_files = [str(f) for f in _as_file_list(test_file)]
    test_files_value = " ".join(test_files)

    if output_dir is None:
        output_dir = CURRENT_DIR / "build"

    cmd = [
        "make",
        "-C",
        str(make_dir),
        f"OUTPUT={output_dir}",
        f"TEST_FILES={test_files_value}",
        f"CC={compiler}",
        f"TARGET={get_test_output_file(test_file, output_dir, prefix=output_prefix, suffix=output_suffix)}",
    ]
    # Build EXTRA_CFLAGS from cflags and defines
    extra_cflags_parts = []
    if cflags:
        extra_cflags_parts.append(cflags)
    if defines:
        for d in defines:
            extra_cflags_parts.append(f"-D{d}")
    if extra_cflags_parts:
        cmd.append(f"EXTRA_CFLAGS={' '.join(extra_cflags_parts)}")
    if cc_wrapper:
        cmd.append(f"CC_WRAPPER={cc_wrapper}")
    if two_phase:
        cmd.append("TWO_PHASE=1")
    # The float ABI is a build-wide choice (compiler flags + which libc/libm/
    # libgcc get linked), so it goes to the Makefile rather than into CFLAGS.
    if float_abi:
        cmd.append(f"FLOAT_ABI={float_abi}")
    if fpu:
        cmd.append(f"FPU={fpu}")
    if extra_objs:
        cmd.append(f"EXTRA_OBJS={' '.join(str(o) for o in extra_objs)}")
    if not ccompat:
        cmd.append("CCOMPAT=")
    return cmd


def build_qemu_command(machine, kernel_file, args=None):
    cmd = f'qemu-system-arm -machine {machine} -nographic -semihosting -kernel {kernel_file}'
    if args:
        cmd += ' -append "' + ' '.join(args) + '"'
    return cmd


def get_binary_size(elf_file):
    """Get binary size metrics using arm-none-eabi-size."""
    metrics = {'text': 0, 'data': 0, 'bss': 0, 'total': 0}

    if not Path(elf_file).exists():
        return metrics

    result = subprocess.run(
        ["arm-none-eabi-size", str(elf_file)],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
    )

    if result.returncode == 0:
        output = result.stdout.decode()
        lines = output.strip().split('\n')
        if len(lines) >= 2:
            # Format: text    data     bss     dec     hex filename
            parts = lines[1].split()
            if len(parts) >= 4:
                metrics['text'] = int(parts[0])
                metrics['data'] = int(parts[1])
                metrics['bss'] = int(parts[2])
                metrics['total'] = int(parts[3])

    return metrics


def parse_time_output(time_file):
    """Parse GNU time -v output."""
    metrics = {'user_time': 0.0, 'sys_time': 0.0, 'max_rss_kb': 0}

    if not time_file.exists():
        return metrics

    content = time_file.read_text()
    max_rss_values = []

    for line in content.split('\n'):
        if 'User time' in line:
            match = re.search(r'(\d+\.?\d*)', line)
            if match:
                metrics['user_time'] += float(match.group(1))
        elif 'System time' in line:
            match = re.search(r'(\d+\.?\d*)', line)
            if match:
                metrics['sys_time'] += float(match.group(1))
        elif 'Maximum resident set size' in line:
            match = re.search(r'(\d+)', line)
            if match:
                max_rss_values.append(int(match.group(1)))

    if max_rss_values:
        metrics['max_rss_kb'] = max(max_rss_values)

    return metrics


def parse_perf_output(perf_data_file, generate_flamegraph=True):
    """Parse perf data and optionally generate a flamegraph SVG.

    Requires:
    - perf (Linux perf tools)
    - For flamegraphs: either 'flamegraph' CLI tool or FlameGraph scripts
    """
    metrics = {'samples': 0, 'flamegraph_file': ''}

    perf_file = Path(perf_data_file)
    if not perf_file.exists():
        return metrics

    perf_env = os.environ.copy()
    perf_env["DEBUGINFOD_URLS"] = DEBUGINFOD_URLS

    # Get sample count from perf report
    result = subprocess.run(
        ["perf", "report", "-i", str(perf_file), "--stdio", "--header"],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        env=perf_env,
    )

    if result.returncode == 0:
        output = result.stdout.decode(errors='replace')
        for line in output.split('\n'):
            if 'sample' in line.lower() and ('event' in line.lower() or 'of' in line.lower()):
                match = re.search(r'(\d+)\s+sample', line.lower())
                if match:
                    metrics['samples'] = int(match.group(1))
                    break

    if not generate_flamegraph:
        return metrics

    # Generate flamegraph
    flamegraph_svg = perf_file.with_suffix('.svg')

    # Try using 'flamegraph' CLI tool first (cargo install flamegraph)
    result = subprocess.run(
        ["which", "flamegraph"],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
    )

    if result.returncode == 0:
        # Use flamegraph CLI - it reads perf.data directly
        result = subprocess.run(
            ["flamegraph", "--perfdata", str(perf_file), "-o", str(flamegraph_svg)],
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
        )
        if result.returncode == 0 and flamegraph_svg.exists():
            metrics['flamegraph_file'] = str(flamegraph_svg)
            return metrics

    # Fallback: use perf script + FlameGraph scripts
    # perf script -> stackcollapse-perf.pl -> flamegraph.pl
    perf_script_result = subprocess.run(
        ["perf", "script", "-i", str(perf_file)],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        env=perf_env,
    )

    if perf_script_result.returncode != 0:
        return metrics

    # Try different collapse tools
    collapse_result = None
    collapse_tools = ["stackcollapse-perf.pl", "inferno-collapse-perf"]
    for tool in collapse_tools:
        try:
            collapse_result = subprocess.run(
                [tool],
                input=perf_script_result.stdout,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
            )
            if collapse_result.returncode == 0:
                break
        except FileNotFoundError:
            continue

    if collapse_result is None or collapse_result.returncode != 0:
        return metrics

    # Try different flamegraph tools
    fg_tools = [
        ["flamegraph.pl", "--title", perf_file.stem],
        ["inferno-flamegraph", "--title", perf_file.stem],
    ]
    for tool_cmd in fg_tools:
        try:
            fg_result = subprocess.run(
                tool_cmd,
                input=collapse_result.stdout,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
            )
            if fg_result.returncode == 0:
                flamegraph_svg.write_bytes(fg_result.stdout)
                metrics['flamegraph_file'] = str(flamegraph_svg)
                break
        except FileNotFoundError:
            continue

    return metrics


def parse_heaptrack_output(heaptrack_prefix):
    """Parse heaptrack output using heaptrack_print."""
    metrics = {'heap_peak_kb': 0, 'allocations': 0, 'temporary_allocs': 0}

    parent = heaptrack_prefix.parent
    # Try both .zst (newer) and .gz (older) extensions
    matches = list(parent.glob(heaptrack_prefix.name + "*.zst"))
    if not matches:
        matches = list(parent.glob(heaptrack_prefix.name + "*.gz"))

    if not matches:
        return metrics, ""

    all_files = sorted(matches)
    result_file = str(all_files[-1])

    total_allocations = 0
    total_temporary = 0
    max_peak = 0

    for gzf in all_files:
        result = subprocess.run(
            ["heaptrack_print", str(gzf)],
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
        )

        output = result.stdout.decode(errors='replace')

        for line in output.split('\n'):
            if 'peak heap memory consumption' in line.lower():
                match = re.search(r'(\d+\.?\d*)\s*([KMGBkmgb])', line)
                if match:
                    value = float(match.group(1))
                    unit = match.group(2).upper()
                    if unit == 'K':
                        pass
                    elif unit == 'M':
                        value *= 1024
                    elif unit == 'G':
                        value *= 1024 * 1024
                    elif unit == 'B':
                        value /= 1024
                    max_peak = max(max_peak, int(value))
            elif line.startswith('calls to allocation functions:'):
                match = re.search(r':\s*(\d+)', line)
                if match:
                    total_allocations += int(match.group(1))
            elif line.startswith('temporary memory allocations:'):
                match = re.search(r':\s*(\d+)', line)
                if match:
                    total_temporary += int(match.group(1))

    metrics['heap_peak_kb'] = max_peak
    metrics['allocations'] = total_allocations
    metrics['temporary_allocs'] = total_temporary

    return metrics, result_file


def parse_callgrind_output(callgrind_file):
    """Parse a callgrind output file for its primary event and summary count."""
    metrics = {'event': '', 'summary': 0}

    cg_file = Path(callgrind_file)
    if not cg_file.exists():
        return metrics, ""

    with cg_file.open('r', encoding='utf-8', errors='replace') as f:
        for line in f:
            if line.startswith('events:'):
                metrics['event'] = line.split(':', 1)[1].strip()
            elif line.startswith('summary:'):
                match = re.search(r'(\d+)', line)
                if match:
                    metrics['summary'] = int(match.group(1))
                break

    return metrics, str(cg_file)


def compile_testcase(test_file, machine, compiler=None, cflags=None, config=None):
    """
    Compile a test case with optional profiling.

    Args:
        test_file: Source file(s) to compile
        machine: QEMU machine type (e.g., "mps2-an505")
        compiler: Path to compiler (deprecated, use config.compiler)
        cflags: Extra CFLAGS (deprecated, use config.extra_cflags)
        config: CompileConfig with all options

    Returns:
        CompileResult with compilation outcome and metrics
    """
    global was_cleaned

    # Handle legacy arguments
    if config is None:
        config = CompileConfig()
    if compiler is not None:
        config.compiler = Path(compiler)
    if cflags is not None:
        config.extra_cflags = cflags

    # Convenience: allow callers to request IR dumping without manually
    # threading -dump-ir through extra_cflags.
    if getattr(config, "dump_ir", False):
        if "-dump-ir" not in (config.extra_cflags or ""):
            config.extra_cflags = (config.extra_cflags + " -dump-ir").strip()

    # `// tcc: no-ccompat` in a source: build it in tcc's safe default mode (a report whose bug only shows there)
    if config.ccompat:
        for f in _as_file_list(test_file):
            try:
                if re.search(r"^\s*//\s*tcc:\s*no-ccompat\b", (CURRENT_DIR / Path(f)).read_text(errors="replace"), re.M):
                    config.ccompat = False
                    break
            except OSError:
                pass

    # Determine output directory
    output_dir = config.output_dir or (CURRENT_DIR / "build")
    output_dir.mkdir(parents=True, exist_ok=True)

    toolchain_problem = _check_toolchain(config.compiler)
    if toolchain_problem:
        return CompileResult(
            success=False,
            elf_file=get_test_output_file(test_file, output_dir, prefix=config.output_prefix, suffix=config.output_suffix),
            output_lines=toolchain_problem.splitlines(),
            compile_time_s=0.0,
            make_command=[],
            error=toolchain_problem,
        )

    if IS_X86_64:
        return _compile_x86_64(test_file, config, output_dir)

    # Setup profiler
    cc_wrapper = None
    if config.profiler and config.profiler.tool != "none":
        if config.profiler.output_dir is None:
            config.profiler.output_dir = output_dir
        config.profiler.output_dir.mkdir(parents=True, exist_ok=True)
        if not config.profiler.output_prefix:
            config.profiler.output_prefix = Path(_primary_file(test_file)).stem
        cc_wrapper = config.profiler.get_wrapper_cmd()

        # Clean old profiler output files
        prefix = config.profiler.output_prefix
        for old_file in list(config.profiler.output_dir.glob(f"heaptrack_{prefix}*.zst")) + \
                        list(config.profiler.output_dir.glob(f"heaptrack_{prefix}*.gz")) + \
                        list(config.profiler.output_dir.glob(f"callgrind_{prefix}.out")) + \
                        list(config.profiler.output_dir.glob(f"time_{prefix}.txt")) + \
                        list(config.profiler.output_dir.glob(f"perf_{prefix}.data")) + \
                        list(config.profiler.output_dir.glob(f"perf_{prefix}.svg")):
            old_file.unlink()

        # xctrace outputs a directory ending with .trace
        old_trace = config.profiler.output_dir / f"xctrace_{prefix}.trace"
        if old_trace.exists():
            shutil.rmtree(old_trace, ignore_errors=True)

    # Build make command
    make_command = build_make_command(
        test_file, machine, str(config.compiler),
        output_dir=output_dir,
        cflags=config.extra_cflags or None,
        defines=config.defines,
        cc_wrapper=cc_wrapper,
        two_phase=config.two_phase,
        output_prefix=config.output_prefix,
        output_suffix=config.output_suffix,
        float_abi=config.float_abi or DEFAULT_FLOAT_ABI,
        fpu=config.fpu or DEFAULT_FPU,
        extra_objs=config.extra_objs,
        ccompat=config.ccompat,
    )

    # Clean if needed
    if config.clean_before_build and not was_cleaned:
        result = subprocess.run(make_command + ["clean"], stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=30)
        if result.returncode != 0:
            raise RuntimeError(f"Clean failed with exit code {result.returncode}")
        was_cleaned = True

    # Compile
    import time
    start = time.perf_counter()
    try:
        timeout_val = config.timeout if config.timeout > 0 else None
        result = _build(make_command, timeout_val)
    except subprocess.TimeoutExpired:
        elapsed = time.perf_counter() - start
        return CompileResult(
            success=False,
            elf_file=get_test_output_file(test_file, output_dir, prefix=config.output_prefix, suffix=config.output_suffix),
            output_lines=["Compilation timed out"],
            compile_time_s=elapsed,
            make_command=make_command,
            error=f"Compilation timed out after {config.timeout} seconds"
        )
    elapsed = time.perf_counter() - start

    elf_file = get_test_output_file(test_file, output_dir, prefix=config.output_prefix, suffix=config.output_suffix)
    output_lines = []
    if result.stdout:
        output_lines.extend(result.stdout.decode('utf-8', errors='replace').splitlines())
    if result.stderr:
        output_lines.extend(result.stderr.decode('utf-8', errors='replace').splitlines())

    compile_result = CompileResult(
        success=(result.returncode == 0),
        elf_file=elf_file,
        output_lines=output_lines,
        compile_time_s=elapsed,
        make_command=make_command,
    )

    for line in output_lines:
        if "ignoring PCH" in line:
            compile_result.pch_ignored = True
            compile_result.pch_warning = line
            break

    def populate_profiler_outputs() -> None:
        if not config.profiler or config.profiler.tool == "none":
            return

        prefix = config.profiler.output_prefix
        if config.profiler.tool == "heaptrack":
            ht_file = config.profiler.output_dir / f"heaptrack_{prefix}"
            ht_metrics, profile_file = parse_heaptrack_output(ht_file)
            compile_result.heap_peak_kb = ht_metrics['heap_peak_kb']
            compile_result.heap_allocations = ht_metrics['allocations']
            compile_result.heap_temporary_allocs = ht_metrics['temporary_allocs']
            compile_result.profile_file = profile_file
        elif config.profiler.tool == "callgrind":
            callgrind_file = config.profiler.output_dir / f"callgrind_{prefix}.out"
            cg_metrics, profile_file = parse_callgrind_output(callgrind_file)
            compile_result.callgrind_event = cg_metrics['event']
            compile_result.callgrind_summary = cg_metrics['summary']
            compile_result.profile_file = profile_file
        elif config.profiler.tool == "time":
            time_file = config.profiler.output_dir / f"time_{prefix}.txt"
            time_metrics = parse_time_output(time_file)
            compile_result.user_time_s = time_metrics['user_time']
            compile_result.sys_time_s = time_metrics['sys_time']
            compile_result.max_rss_kb = time_metrics['max_rss_kb']
            compile_result.profile_file = str(time_file)
        elif config.profiler.tool == "perf":
            perf_file = config.profiler.output_dir / f"perf_{prefix}.data"
            compile_result.profile_file = str(perf_file)
            if getattr(config.profiler, 'perf_postprocess', True):
                perf_metrics = parse_perf_output(perf_file, generate_flamegraph=True)
                compile_result.perf_samples = perf_metrics['samples']
                compile_result.flamegraph_file = perf_metrics['flamegraph_file']
            # Also parse time output if measure_memory was enabled
            if getattr(config.profiler, 'measure_memory', True):
                time_file = config.profiler.output_dir / f"time_{prefix}.txt"
                if time_file.exists():
                    time_metrics = parse_time_output(time_file)
                    compile_result.user_time_s = time_metrics['user_time']
                    compile_result.sys_time_s = time_metrics['sys_time']
                    compile_result.max_rss_kb = time_metrics['max_rss_kb']
        elif config.profiler.tool == "xctrace":
            trace_file = config.profiler.output_dir / f"xctrace_{prefix}.trace"
            if trace_file.exists():
                compile_result.profile_file = str(trace_file)

    if result.returncode != 0:
        compile_result.error = (result.stderr.decode('utf-8', errors='replace') if result.stderr else "") + \
                               (result.stdout.decode('utf-8', errors='replace') if result.stdout else "")
        populate_profiler_outputs()
        return compile_result

    # Get binary size
    size_metrics = get_binary_size(elf_file)
    compile_result.text_size = size_metrics['text']
    compile_result.data_size = size_metrics['data']
    compile_result.bss_size = size_metrics['bss']
    compile_result.total_size = size_metrics['total']

    populate_profiler_outputs()

    return compile_result


def _compile_x86_64(test_file, config, output_dir):
    """x86_64: x86_64-tcc compiles and links in one step (glibc, its own
    linker); the result runs on this host (prepare_test)."""
    elf_file = get_test_output_file(test_file, output_dir, prefix=config.output_prefix, suffix=config.output_suffix)
    cmd = [str(config.compiler)]
    if config.ccompat:
        cmd.append("-ccompat")
    cmd += list(X86_64_FLAGS)
    cmd += shlex.split(config.extra_cflags or "")
    if config.two_phase:
        cmd.append("-two-phase")
    cmd += [f"-D{d}" for d in (config.defines or [])]
    cmd += [str(f) for f in _as_file_list(test_file)]
    cmd += [str(o) for o in (config.extra_objs or [])]
    cmd += ["-o", str(elf_file), "-lm"]
    start = time.perf_counter()
    try:
        result = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                timeout=config.timeout if config.timeout > 0 else None)
    except subprocess.TimeoutExpired:
        return CompileResult(success=False, elf_file=elf_file, output_lines=["Compilation timed out"],
                             compile_time_s=time.perf_counter() - start, make_command=cmd,
                             error=f"Compilation timed out after {config.timeout} seconds")
    out = (result.stdout or b"").decode("utf-8", "replace") + (result.stderr or b"").decode("utf-8", "replace")
    return CompileResult(success=result.returncode == 0, elf_file=elf_file, output_lines=out.splitlines(),
                         compile_time_s=time.perf_counter() - start, make_command=cmd,
                         error="" if result.returncode == 0 else out)


def prepare_test(machine, kernel_file, args=None):
    if IS_X86_64:
        # The test binary itself, no emulator: same output/exit-status interface.
        return SubprocessSUT(shlex.join([str(kernel_file)] + [str(a) for a in (args or [])]))
    # A reused QEMU per test process (qemu_persistent.py) where the run allows
    # it; TCC_IRTEST_PERSISTENT_QEMU=0 or a pexpect run always starts one.
    if os.environ.get("TINYCC_IRTEST_USE_PEXPECT", "").strip() not in {"1", "true", "TRUE"}:
        import qemu_persistent
        sut = qemu_persistent.POOL.acquire(machine, kernel_file, args)
        if sut is not None:
            return sut
    qemu_command = build_qemu_command(machine, kernel_file, args)
    # Prefer pipe-based execution by default.
    #
    # Python distributions have started warning about pty.forkpty() in
    # multi-threaded processes, and pytest/xdist commonly creates that setup.
    # The pipe-based wrapper provides the subset of pexpect API used by these
    # tests, so keep PTYs as an opt-in fallback for local debugging only.
    force_pexpect = os.environ.get("TINYCC_IRTEST_USE_PEXPECT", "")
    if force_pexpect.strip() not in {"1", "true", "TRUE"}:
        return SubprocessSUT(qemu_command)

    # Otherwise, use a wide pseudo-terminal so long lines aren't wrapped.
    sut = pexpect.spawn(qemu_command)
    sut.setwinsize(200, 1000)
    return sut


def run_test(test_file, machine, args=None, cflags=None, defines=None, config=None):
    """
    Compile and prepare a test for QEMU execution.

    Args:
        test_file: Source file(s) to compile
        machine: QEMU machine type
        args: Arguments to pass to the test program
        cflags: Extra CFLAGS (deprecated, use config)
        defines: List of defines (deprecated, use config)
        config: CompileConfig for compilation options

    Returns:
        Tuple of (pexpect.spawn, output_lines)
    """
    test_files = [CURRENT_DIR / Path(f) for f in _as_file_list(test_file)]

    # Use new compile_testcase with config
    if config is None:
        config = CompileConfig()
    if cflags:
        config.extra_cflags = cflags
    if defines:
        config.defines = defines

    compile_result = compile_testcase(test_files, machine, config=config)

    if not compile_result.success:
        raise RuntimeError(f"Build failed: {compile_result.error}")

    sut = prepare_test(machine, compile_result.elf_file, args)

    # Enable logging to file (name follows built ELF, so it naturally includes prefix/suffix)
    log_path = compile_result.elf_file.with_name(f"{compile_result.elf_file.stem}_output.log")
    log_file = open(log_path, "wb")
    if config and config.extra_cflags:
        log_file.write(f"=== EXTRA_CFLAGS: {config.extra_cflags} ===\n".encode())
    sut.logfile = log_file

    return sut, compile_result.output_lines


# Legacy function signature for backwards compatibility
def reset_clean_state():
    """Reset the global clean state (useful for test isolation)."""
    global was_cleaned
    was_cleaned = False
