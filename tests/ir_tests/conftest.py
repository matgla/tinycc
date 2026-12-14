"""Pytest configuration for ir_tests."""

import fnmatch
import gc
import os
import re
from pathlib import Path

import pytest


def pytest_addoption(parser):
    parser.addoption(
        "--update",
        action="store_true",
        default=False,
        help="Regenerate .expected files from current compiler output",
    )
    parser.addoption(
        "--require-dump-ir",
        action="store_true",
        default=False,
        help="Fail instead of skipping when -dump-ir-passes support is unavailable",
    )
    # --compiler is normally provided by the parent tests/conftest.py, but that
    # conftest is not loaded when pytest is invoked from inside tests/ir_tests/
    # (as `make test-golden-ir` does). Register it here too, tolerating the
    # duplicate when both conftests are active (running from tests/).
    try:
        parser.addoption(
            "--compiler",
            action="store",
            default=None,
            help="Path to the armv8m-tcc cross compiler",
        )
    except ValueError:
        pass
    # Likewise --target (tests/conftest.py registers it for runs from tests/).
    try:
        parser.addoption(
            "--target",
            action="store",
            default=None,
            choices=("armv8m", "x86_64"),
            help="armv8m (QEMU, default) or x86_64 (native; docs/plans/x86_64_target.md)",
        )
    except ValueError:
        pass


EXCLUSIONS_FILE = Path(__file__).parent / "x86_64_exclusions.txt"


def load_x86_64_exclusions(path=EXCLUSIONS_FILE):
    """[(pattern, reason)] from x86_64_exclusions.txt: `PATTERN  # REASON`
    per line, PATTERN an fnmatch over `FILE::TEST_NAME` (e.g.
    `test_qemu.py::test_hard_float_execution[*]`) in which `[` and `]` are
    literal (pytest ids are full of them).  Every entry needs a reason."""
    out = []
    for n, line in enumerate(path.read_text().splitlines(), 1):
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        pattern, sep, reason = line.partition("#")
        if not sep or not reason.strip():
            raise SystemExit(f"{path}:{n}: exclusion without a reason: {line}")
        pat = pattern.strip().replace("[", "\0").replace("]", "[]]").replace("\0", "[[]")
        out.append((pat, reason.strip()))
    return out


def _spread_heavy(config, items):
    """Under xdist, start every @pytest.mark.heavy test first on its own worker.

    Collected where they fall, the multi-second tests (the IR-check corpus
    shards, ...) began only once most of the suite had run and ended it with a
    tail the other workers sat out.  Worksteal (`--dist worksteal`) gives the
    workers contiguous blocks of the collection, front to back, and steals from
    the back of a queue; so a heavy test placed at the front of a block runs
    first on that worker.  The blocks are computed the way the scheduler cuts
    them.  Every worker sorts its own collection identically, as xdist needs.
    """
    # (Workers see dist='no' whatever the controller runs; under another
    # scheduler the placement is merely arbitrary.)
    workerinput = getattr(config, "workerinput", None)
    if not workerinput:
        return
    workers = int(workerinput.get("workercount", 1))
    heavy = [it for it in items if it.get_closest_marker("heavy")]
    if workers < 2 or not heavy:
        return
    rest = [it for it in items if not it.get_closest_marker("heavy")]
    starts, pos, left = [], 0, len(items)
    for i in range(workers):
        starts.append(pos)
        n = left // (workers - i)
        pos += n
        left -= n
    slots = {starts[j % workers] + j // workers: it for j, it in enumerate(heavy)}
    it_rest = iter(rest)
    items[:] = [slots[i] if i in slots else next(it_rest) for i in range(len(items))]


_LEVEL_RE = re.compile(r"-O([0-3s]|fast|g)?$")


def _level_of(item):
    """The -O level an instance is parametrized with ('-O2', ...), or None."""
    spec = getattr(item, "callspec", None)
    if spec is None:
        return None
    for value in spec.params.values():
        for v in (value if isinstance(value, (tuple, list)) else (value,)):
            if isinstance(v, str) and v.split() and _LEVEL_RE.match(v.split()[0]):
                return v.split()[0]
    return None


def _select_scope(config, items):
    """`make test` runs a subset, `make full-test` everything.

    TCC_TEST_LEVELS=O0,O2 drops the instances of a level-parametrized test at
    the other levels -- unless the test has no instance at a listed level (an
    -Os-only regression test), which then runs as before.  Unset or `all`: every
    level.  @pytest.mark.full tests (the IR interpreter/verifier over the corpus,
    ...) run only with TCC_TEST_FULL=1.
    """
    levels = os.environ.get("TCC_TEST_LEVELS", "all").strip()
    keep_full = os.environ.get("TCC_TEST_FULL", "") == "1"
    if levels in ("", "all") and keep_full:
        return
    wanted = None if levels in ("", "all") else {"-" + l.strip().lstrip("-") for l in levels.split(",") if l.strip()}
    has_wanted = set()
    if wanted is not None:
        for it in items:
            if _level_of(it) in wanted:
                has_wanted.add((it.module.__name__ if it.module else "", it.originalname))
    kept, dropped = [], []
    for it in items:
        lvl = _level_of(it)
        if not keep_full and it.get_closest_marker("full"):
            dropped.append(it)
        elif wanted is not None and lvl is not None and lvl not in wanted \
                and (it.module.__name__ if it.module else "", it.originalname) in has_wanted:
            dropped.append(it)
        else:
            kept.append(it)
    if dropped:
        config.hook.pytest_deselected(items=dropped)
        items[:] = kept


# trylast: after -m/-k deselection, which would shift the heavy tests' slots.
@pytest.hookimpl(trylast=True)
def pytest_collection_modifyitems(config, items):
    _select_scope(config, items)
    _spread_heavy(config, items)
    if os.environ.get("TCC_TEST_TARGET") != "x86_64":
        return
    rules = load_x86_64_exclusions()
    for item in items:
        key = f"{Path(str(item.fspath)).name}::{item.name}"
        for pattern, reason in rules:
            if fnmatch.fnmatchcase(key, pattern):
                item.add_marker(pytest.mark.skip(reason=f"x86_64 exclusion: {reason}"))
                break


def pytest_collection_finish(session):
    """Take the collected tree out of the garbage collector's walks.

    ~30 000 test items and their parametrization live for the whole session; every
    full collection during the run traversed them again, in each of the 32
    workers.  Frozen, they are skipped.  pytest's own five collections at the end
    (unraisableexception.gc_collect_harder) cost 0.5 s a worker, on the run's
    tail; one is enough to surface an unraisable exception of the last test."""
    gc.collect()
    gc.freeze()
    try:
        from _pytest.unraisableexception import gc_collect_iterations_key
        session.config.stash[gc_collect_iterations_key] = 1
    except ImportError:
        pass


def pytest_configure(config):
    """Register custom markers."""
    # Before the test modules import qemu_run / tcc_target, which read it.
    target = config.getoption("--target", default=None)
    if target:
        os.environ["TCC_TEST_TARGET"] = target
    config.addinivalue_line("markers", "gcc_torture: GCC torture tests")
    config.addinivalue_line("markers", "gcc_compile: GCC compile-only tests")
    config.addinivalue_line("markers", "gcc_execute: GCC execute tests")
    config.addinivalue_line("markers", "slow: Slow tests (long timeout)")
    config.addinivalue_line("markers", "golden_ir: golden IR snapshot test")
    config.addinivalue_line("markers", "heavy: takes seconds; started first under xdist worksteal")
    config.addinivalue_line("markers", "full: only in `make full-test` (TCC_TEST_FULL=1)")
