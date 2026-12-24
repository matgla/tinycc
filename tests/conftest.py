"""Shared pytest options for the tinycc tests tree."""


def pytest_addoption(parser):
    parser.addoption(
        "--compiler",
        action="store",
        default=None,
        help="Path to the armv8m-tcc cross compiler",
    )
    parser.addoption(
        "--target",
        action="store",
        default=None,
        choices=("armv8m", "x86_64"),
        help="armv8m (QEMU, default) or x86_64 (native; docs/plans/x86_64_target.md)",
    )
