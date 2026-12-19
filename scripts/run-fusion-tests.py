#!/usr/bin/env python3
"""Run the active Fusion QAM Python regression suite. No skipped tests accepted."""
from pathlib import Path
import sys
import unittest


def main():
    directory = Path(__file__).resolve().parent / "tests"
    suite = unittest.defaultTestLoader.discover(str(directory), pattern="test_*.py")
    result = unittest.TextTestRunner(verbosity=2).run(suite)
    if not result.testsRun or result.skipped:
        print("FAIL: empty or skipped Fusion regression coverage", file=sys.stderr)
        return 1
    return 0 if result.wasSuccessful() else 1


if __name__ == "__main__":
    sys.exit(main())
