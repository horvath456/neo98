#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Build target and renderer selection for the public host commands."""
import os
from pathlib import Path
import platform
import sys

TARGETS = ('auto', 'macos-arm64', 'macos-x64', 'linux-x64', 'linux-arm64', 'rpi5')
LINUX = ('linux-x64', 'linux-arm64', 'rpi5')
GPUS = ('auto', 'metal', 'vulkan', 'none')


def is_rpi5_hardware():
    if sys.platform != 'linux':
        return False
    model = Path('/proc/device-tree/model')
    try:
        return model.is_file() and 'raspberry pi 5' in model.read_text(errors='ignore').lower()
    except OSError:
        return False


def add_arguments(parser):
    parser.add_argument('--target', choices=TARGETS, default='auto',
                        help='build/run: host target; auto uses this machine; rpi5 tunes linux-arm64 for Cortex-A76/V3DV; cross compilation is unavailable')
    parser.add_argument('--gpu', choices=GPUS, default='auto',
                        help='build/run: Metal on macOS, Vulkan on Linux; none disables hardware 3D; CLI uses none')
    parser.add_argument('--host-media', action='store_true',
                        help='build/run/app/dmg: build Kodi on the host in (Media Center 98 and its add-on in Kodi; '
                             '), the gimmick of the phone and the tablet; '
                             'same as NEO98_WITH_HOST_MEDIA=1')


def resolve(target='auto', gpu='auto', *, cli=False):
    machine = platform.machine().lower()
    local = ('linux-x64' if sys.platform == 'linux' and machine in ('x86_64', 'amd64') else
             'linux-arm64' if sys.platform == 'linux' and machine == 'aarch64' else
             'macos-arm64' if sys.platform == 'darwin' and machine in ('arm64', 'aarch64') else
             'macos-x64' if sys.platform == 'darwin' and machine == 'x86_64' else None)
    if target not in TARGETS or gpu not in GPUS:
        raise RuntimeError('Unknown host target or GPU backend')
    if sys.platform == 'linux' and (machine.startswith('armv') or local == 'linux-arm64' and sys.maxsize <= 2 ** 32):
        # The 32-bit Raspberry Pi OS may run a 64-bit kernel under its programs.
        raise RuntimeError('This is a 32-bit system. On a Raspberry Pi install the 64-bit Raspberry Pi OS '
                           '(docs/RASPBERRY-PI.md)')
    if local is None:
        raise RuntimeError('The host requires macOS, Linux x86_64 or Linux ARM64')
    if target == 'rpi5':
        if local != 'linux-arm64':
            raise RuntimeError(f'--target rpi5 cannot build on {sys.platform} {machine}; requires Linux ARM64')
        selected_target = 'rpi5'
    elif target != 'auto' and target != local:
        raise RuntimeError(f'--target {target} cannot build on {sys.platform} {machine}; cross compilation is unavailable')
    else:
        selected_target = local
    if cli:
        if gpu not in ('auto', 'none'):
            raise RuntimeError('The CLI build has no GPU backend; use --gpu none or omit --gpu')
        return selected_target, 'none'
    selected = gpu if gpu != 'auto' else os.environ.get('NEO98_GPU') or (
        'vulkan' if selected_target in LINUX else 'metal')
    allowed = ('vulkan', 'none') if selected_target in LINUX else ('metal', 'none')
    if selected not in allowed:
        raise RuntimeError(f'GPU backend {selected!r} is unavailable for {selected_target}; choose {" or ".join(allowed)}')
    return selected_target, selected


def configure(target='auto', gpu='auto', *, cli=False):
    target, gpu = resolve(target, gpu, cli=cli)
    os.environ['NEO98_GPU'] = gpu
    if target == 'rpi5' or (target == 'linux-arm64' and 'NEO98_RPI5' not in os.environ and is_rpi5_hardware()):
        os.environ['NEO98_RPI5'] = '1'
    if target in LINUX:
        os.environ['NEO98_WITH_VULKAN'] = '1' if gpu == 'vulkan' else '0'
    return target, gpu
