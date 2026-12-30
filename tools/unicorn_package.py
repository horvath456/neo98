# SPDX-License-Identifier: GPL-2.0-or-later
"""The Unicorn of the pip package in build/analysis-venv, which test runners link.

Its folder carries the version of Python and its name the system: the path
of one Mac (python3.14, libunicorn.2.dylib) was written into the tests, and
their runners could not be linked on Linux ARM64. On Linux x64 the runners
have no Unicorn (tools/native_app.py, unicorn_link) and the path is not used.
"""
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]


def library(root=ROOT):
    name = 'libunicorn.2.dylib' if sys.platform == 'darwin' else 'libunicorn.so.2'
    folder = Path(root) / 'build/analysis-venv/lib'
    found = sorted(folder.glob(f'python3*/site-packages/unicorn/lib/{name}'))
    return found[-1] if found else folder / f'python3/site-packages/unicorn/lib/{name}'
