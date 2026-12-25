"""Shared stderr logging and exit-code vocabulary for supported tool CLIs.
Public stdout is reserved for result data; diagnostics never mix with JSON.
"""
import logging
import sys
import subprocess
from contextlib import contextmanager
from enum import IntEnum


class Exit(IntEnum):
    OK = 0
    FAILED = 1
    INVALID = 2
    CANCELLED = 3  # scene editor protocol only


def add_verbose(parser):
    parser.add_argument("--verbose", action="store_true",
                        help="include debug diagnostics on stderr")


def configure(name, verbose=False):
    """Use a dedicated logger, independent of global logging configuration."""
    logger = logging.getLogger(name)
    logger.handlers.clear()
    handler = logging.StreamHandler(sys.stderr)
    handler.setFormatter(logging.Formatter("%(levelname)s %(name)s: %(message)s"))
    logger.addHandler(handler)
    logger.setLevel(logging.DEBUG if verbose else logging.INFO)
    logger.propagate = False
    return logger


def parse_cli(parser, name, argv=None):
    """Add the common verbosity switch; preserve argparse's exit 2."""
    add_verbose(parser)
    args = parser.parse_args(argv)
    logger = configure(name, args.verbose)
    logger.debug("arguments parsed")
    return args


def get_logger(name):
    """Get the CLI logger without replacing its configured verbosity."""
    logger = logging.getLogger(name)
    if not logger.handlers:
        logger = configure(name)
    return logger


def report_error(name, message, exc):
    logger = get_logger(name)
    logger.error("%s: %s", message, exc)
    logger.debug("failure details", exc_info=True)


@contextmanager
def cli_failures(name, failure=Exit.FAILED):
    """Report expected operational failures without changing explicit exits."""
    try:
        yield
    except (OSError, ValueError, RuntimeError, TypeError, KeyError, subprocess.SubprocessError) as exc:
        report_error(name, "command failed", exc)
        raise SystemExit(failure) from None
