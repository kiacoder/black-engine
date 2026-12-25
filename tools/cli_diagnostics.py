"""Shared stderr logging and exit-code vocabulary for supported tool CLIs.
Public stdout is reserved for result data; diagnostics never mix with JSON.
"""
import logging
import sys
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
