#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Host unit tests for the guest network: tools/host_ethernet.h,
the router behind its packet driver (DHCP, BOOTP, ARP, ICMP echo, DNS, UDP and TCP
against servers of this host, TCP with lost segments),
tools/host_modem.h, the modem on its COM port (AT commands, dialing a
server of this host, +++, hanging up), and the loopback-only guest gateway.
clang++ with ASan/UBSan.

    build/analysis-venv/bin/python tools/test_host_network_native.py
"""
from pathlib import Path
import argparse
import subprocess
import sys

P = Path(__file__).resolve()
ROOT = next(p for p in P.parents if (p / 'neo98.py').exists() and (p / 'build/analysis-venv').exists())
sys.path.insert(0, str(ROOT))
import neo98  # noqa: E402

parser = argparse.ArgumentParser()
parser.add_argument('--out', type=Path, default=None)
args = parser.parse_args()
OUT = (args.out or neo98.output_directory('host-network')).resolve()
OUT.mkdir(parents=True, exist_ok=True)

env = neo98.tool_environment()
env['UBSAN_OPTIONS'] = 'halt_on_error=1:print_stacktrace=1'
env['ASAN_OPTIONS'] = 'halt_on_error=1'
for name in ('host_ethernet', 'host_modem', 'host_gateway'):
    binary = OUT / f'test-{name}'
    build = subprocess.run(
        ['clang++', '-std=c++17', '-O1', '-g', '-Wall', '-fsanitize=address,undefined', '-pthread',
         str(ROOT / f'tools/test_{name}_native.cpp'), '-o', str(binary)],
        env=env, capture_output=True, text=True)
    (OUT / f'{name}-build.log').write_text(build.stdout + build.stderr)
    if build.returncode:
        print(build.stdout + build.stderr)
    build.check_returncode()
    run = subprocess.run([str(binary)], cwd=OUT, env=env, capture_output=True, text=True, timeout=180)
    (OUT / f'{name}-run.log').write_text(run.stdout + run.stderr)
    if run.returncode:
        print(run.stdout + run.stderr)
    run.check_returncode()
    print(run.stdout.strip())
