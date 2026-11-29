# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Andreas Horvath
"""Read native function and data registrations without running build generators."""
from pathlib import Path
import re

SPEC = re.compile(r'\{\s*"([A-Z0-9]+\.DLL)"\s*,\s*"([^"]+)"\s*,\s*([\da-fA-FxXuU\s|]+)\}')


def read_catalog(root: Path):
    app = (root / "src/x86_app.cpp").read_text()
    body = app.split("const ApiSpec specs[] =", 1)[1].split("};", 1)[0]
    specs = {}
    for dll, name, encoded in SPEC.findall(body):
        key = (dll, name)
        value = 0
        for constant in encoded.split("|"):
            value |= int(constant.strip().rstrip("uU"), 0)
        if key in specs:
            raise ValueError(f"Duplicate ApiSpec: {dll}!{name}")
        specs[key] = value
    if not specs or len(specs) != len(re.findall(r'\{\s*"', body)):
        raise ValueError("Unparsed ApiSpec expression; update the catalog reader")
    # NativeProcedure publishes this legacy variable itself. The other data
    # symbols are declared by the actual locale and startup providers below.
    if '!strcmp(name, "_adjust_fdiv")' not in app:
        raise ValueError("The direct CRT data publisher changed; update the catalog reader")
    data = {"_adjust_fdiv"}
    for path, method in (("src/x86_locale.cpp", "LocaleExport"), ("src/x86_args.cpp", "ArgumentsExport"), ("src/x86_crt_time.inc", "CrtTimeExport")):
        body = (root / path).read_text().split(f"Application::{method}(", 1)[1].split("\n}", 1)[0]
        names = re.findall(r'!strcmp\(name,\s*"([^"]+)"\)', body)
        if not names:
            raise ValueError(f"No data exports parsed from {method}")
        data.update(names)
    return specs, data


def _array(text, name):
    match = re.search(r'\b' + name + r'\[\]\s*=\s*\{(.*?)\n?\};', text, re.S)
    return match[1] if match else ''


def read_contracts(root: Path):
    """The ordinal aliases and the reproduced failure contracts of the native DLLs.

    Answers (aliases, failures): aliases maps (dll, 'ordinal_N') to the name
    the export carries in the original's directory (NativeExportAliases and
    ExportContractAliases of src/interface_*.h, the tables NativeProcedure
    of src/x86_app.cpp looks an ordinal up in); failures holds (dll, name)
    and (dll, 'ordinal_N') of every export Windows 98 itself answers with an
    error, which the port reproduces: ExportContractOriginalErrors and the
    hand written Original*UnsupportedExports tables x86_app.cpp names with
    their DLL. Both used to be generated into build/generated/ and are
    checked in under src/ now; build/generated/ is still read for an older
    tree.
    """
    headers = [*root.glob('src/interface_*.h'), *root.glob('src/*exports.h'),
               *root.glob('build/generated/*unsupported.h'), *root.glob('build/generated/native_module_exports.h')]
    texts = {path: path.read_text(errors='replace') for path in dict.fromkeys(headers)}
    aliases, failures = {}, set()
    entry = r'\{\s*"([A-Z0-9.]+)"\s*,\s*(?:"([^"]+)"|nullptr)\s*,\s*(\d+)'
    for text in texts.values():
        for table in ('NativeExportAliases', 'ExportContractAliases'):
            for dll, name, ordinal in re.findall(entry, _array(text, table)):
                if name:
                    aliases.setdefault((dll, 'ordinal_' + ordinal), name)
        for dll, name, ordinal in re.findall(entry, _array(text, 'ExportContractOriginalErrors')):
            failures.add((dll, 'ordinal_' + ordinal))
            if name:
                failures.add((dll, name))
    source = (root / 'src/x86_app.cpp').read_text()
    # The dispatcher spells these blocks with and without spaces, so the
    # pattern stays whitespace tolerant; otherwise a compactly written table
    # looks like a gap although the contract is already reproduced.
    tables = {}
    for dll, table in re.findall(
            r'if\s*\(\s*item\.argc\s*==\s*0xffffffff\s*&&\s*Equal\(\s*dll\s*,\s*"([^"]+)"\s*\)\s*\)\s*'
            r'for\s*\(\s*const auto\s*&entry\s*:\s*(\w+)\s*\)', source):
        tables.setdefault(table, set()).add(dll)
    for text in texts.values():
        for table, dlls in tables.items():
            for name, ordinal in re.findall(r'\{\s*(?:"([^"]+)"|nullptr)\s*,\s*(\d+)', _array(text, table)):
                for dll in dlls:
                    failures.add((dll, 'ordinal_' + ordinal))
                    if name:
                        failures.add((dll, name))
    return aliases, failures
