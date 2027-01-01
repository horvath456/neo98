# SPDX-License-Identifier: GPL-2.0-or-later
"""COFF/PE symbols for the shared state layout writer on Windows."""
import hashlib
import json
import os
from functools import lru_cache
from pathlib import Path
import re
import shutil
import subprocess


def install(layout):
    candidates = [os.environ.get('NEO98_DWARFDUMP'),
                  shutil.which('llvm-dwarfdump'),
                  r'C:\msys64\clangarm64\bin\llvm-dwarfdump.exe',
                  r'C:\msys64\clang64\bin\llvm-dwarfdump.exe']
    layout.DWARFDUMP = next((path for path in candidates if path and Path(path).is_file()), None)
    if not layout.DWARFDUMP:
        raise RuntimeError('llvm-dwarfdump is missing. Install the MSYS2 clangarm64/clang64 LLVM tools.')
    layout.CACHE = layout.CACHE / ('pe-' + hashlib.sha256(Path(__file__).read_bytes()).hexdigest()[:12])

    def tool(name):
        found = shutil.which(name) or str(Path(layout.DWARFDUMP).parent / (name + '.exe'))
        return found

    @lru_cache(maxsize=1024)
    def nm(path):
        text = subprocess.check_output([tool('llvm-nm'), '-a', '-p', str(path)], text=True, errors='replace')
        rows = []
        for line in text.splitlines():
            parts = line.split()
            if len(parts) != 3 or parts[1] in ('U', 'u', 'a', 'N'):
                continue
            address, kind, name = int(parts[0], 16), parts[1], parts[2]
            if name.startswith('.') or name.startswith('@') or name.startswith('$'):
                continue
            if kind in 'TtDdBbRrVvWwSsCc':
                rows.append((address, kind, '_' + name, ''))
        return rows

    def source_objects(binary):
        manifest = json.loads(Path(str(binary) + '.objects.json').read_text())

        def runtime(source):
            return source.suffix == '.cpp' and (layout.ROOT / 'src' / source.name).exists() and \
                (source.parent == layout.ROOT / 'src' or layout.ROOT / 'build' in source.parents)
        return {Path(row['source']): Path(row['object']) for row in manifest if runtime(Path(row['source']))}

    def symbols(obj):
        return {address: name for address, kind, name, source in nm(obj)}

    def function_linkage(entry, entries):
        function = entry.parent
        while function is not None and function.tag != 'DW_TAG_subprogram':
            function = function.parent
        seen = set()
        while function is not None and function.offset not in seen:
            seen.add(function.offset)
            linkage = function.text('DW_AT_linkage_name')
            if linkage:
                return linkage
            reference = function.reference('DW_AT_specification') or function.reference('DW_AT_abstract_origin')
            if reference is not None:
                function = entries.get(reference)
                continue
            function = function.parent
            while function is not None and function.tag != 'DW_TAG_subprogram':
                function = function.parent
        return None

    @lru_cache(maxsize=1024)
    def tls_symbols(obj):
        # MinGW thread-locals are not always named .tls$$. DWARF marks them.
        # A concrete function often names itself only through abstract_origin.
        entries, _, _ = layout.parse_dwarf(obj)
        found = set()
        for entry in entries.values():
            if entry.tag != 'DW_TAG_variable':
                continue
            location = entry.attributes.get('DW_AT_location') or ''
            if 'DW_OP_GNU_push_tls_address' not in location:
                continue
            declaration = entry
            reference = entry.reference('DW_AT_specification') or entry.reference('DW_AT_abstract_origin')
            if reference is not None:
                declaration = entries.get(reference, entry)
            linkage = declaration.text('DW_AT_linkage_name') or entry.text('DW_AT_linkage_name')
            if linkage:
                found.add('_' + linkage)
                continue
            name = declaration.text('DW_AT_name') or entry.text('DW_AT_name')
            function = function_linkage(entry, entries) or function_linkage(declaration, entries)
            if name and function and function.startswith('_Z'):
                found.add('__ZZ' + function[2:] + 'E' + str(len(name)) + name)
        return found

    def data_symbols(obj):
        # Thread-local statics are not part of a saved state.
        text = subprocess.check_output([tool('llvm-nm'), '-a', '-p', str(obj)], text=True, errors='replace')
        tls = {'_' + line.split()[-1][len('.tls$$'):] for line in text.splitlines()
               if line.split() and line.split()[-1].startswith('.tls$$')}
        tls |= tls_symbols(str(obj))
        return {name for address, kind, name, source in nm(obj) if kind in 'dDbBcC' and name not in tls}

    def global_sizes(binary):
        return {}

    original_init = layout.Unit.__init__

    def init(unit, source, obj):
        unit.obj = obj
        unit.elf_data = {name for address, kind, name, source in nm(obj)}
        original_init(unit, source, obj)

    @lru_cache(maxsize=1024)
    def address_symbols(path):
        text = subprocess.check_output([tool('llvm-readobj'), '--relocs', str(path)], text=True, errors='replace')
        rows = {}
        section = ''
        offset = None
        symbol = None
        for line in text.splitlines():
            match = re.search(r'Section \(\d+\) (\S+)', line)
            if match:
                section = match.group(1)
                continue
            match = re.search(r'Offset: (0x[0-9a-fA-F]+)', line)
            if match:
                offset = int(match.group(1), 16)
                symbol = None
                continue
            match = re.search(r'Symbol: (\S+)', line)
            if match and section == '.debug_addr' and offset is not None:
                symbol = match.group(1)
                rows[offset // 8] = '_' + symbol
        return rows

    @lru_cache(maxsize=16384)
    def variable_name(symbol):
        name = subprocess.check_output([tool('llvm-cxxfilt'), symbol[1:]], text=True).strip()
        stop = name.rfind(')::')
        if stop >= 0:
            depth = 1
            at = stop - 1
            while at >= 0 and depth:
                depth += (name[at] == ')') - (name[at] == '(')
                at -= 1
            if not depth:
                name = name[:at + 1] + '()' + name[stop + 1:]
        return name

    def variable_cached(unit, entry):
        location = entry.attributes.get('DW_AT_location')
        if not location or not location.startswith(('DW_OP_addr ', 'DW_OP_addrx ')):
            return
        declaration = unit.dies.get(entry.reference('DW_AT_specification') or entry.reference('DW_AT_abstract_origin'), entry)
        kind = declaration.reference('DW_AT_type') or entry.reference('DW_AT_type')
        link = declaration.text('DW_AT_linkage_name') or entry.text('DW_AT_linkage_name')
        symbol = '_' + link if link else None
        match = re.match(r'DW_OP_addrx (0x[0-9a-f]+)$', location)
        if not symbol and match:
            symbol = address_symbols(unit.obj).get(int(match[1], 16))
        # COFF objects leave every static at address 0, and a function-local
        # static often has no linkage name. Rebuild the Itanium local symbol.
        if not symbol:
            name = declaration.text('DW_AT_name') or entry.text('DW_AT_name')
            function = entry.parent
            while function is not None and function.tag != 'DW_TAG_subprogram':
                function = function.parent
            linkage = None
            while function is not None and linkage is None:
                linkage = function.text('DW_AT_linkage_name')
                reference = function.reference('DW_AT_specification') or function.reference('DW_AT_abstract_origin')
                function = unit.dies.get(reference) if reference is not None else None
            if name and linkage and linkage.startswith('_Z'):
                symbol = '__ZZ' + linkage[2:] + 'E' + str(len(name)) + name
                # A constructor or destructor has C1/C2 and D1/D2 forms.
                if symbol not in unit.elf_data and ('C1E' in linkage or 'C2E' in linkage or 'D1E' in linkage or 'D2E' in linkage):
                    other = linkage.replace('C1E', 'C2E').replace('C2E', 'C1E').replace('D1E', 'D2E').replace('D2E', 'D1E')
                    candidate = '__ZZ' + other[2:] + 'E' + str(len(name)) + name
                    if candidate in unit.elf_data:
                        symbol = candidate
            if not symbol and name and ('_' + name) in unit.elf_data:
                symbol = '_' + name
        if symbol and kind is not None and symbol in unit.elf_data:
            name = variable_name(symbol) if symbol.startswith('__ZZ') else layout.qualified(declaration, unit.dies)
            unit.variables.append((name, symbol, kind))

    def linked_addresses(binary):
        objects = {Path(source).name: obj.name for source, obj in source_objects(binary).items()}
        by_object, by_name, sections, guards = {}, {}, {}, {}
        writable = {address for address, kind, name, source in nm(binary) if kind in 'dDbB'}
        seen = {}
        for address, kind, name, source in nm(binary):
            sections[address, name] = '__DATA,__data' if address in writable else '__TEXT,__const'
            seen.setdefault(name, set()).add(address)
            if name.startswith('__ZGV'):
                guards.setdefault(name, []).append(address)
        # A name that the linker kept once can be found by that name alone.
        # Anonymous-namespace statics such as `devices` are spelled the same in
        # every file, and each file has its own address.
        for name, addresses in seen.items():
            if len(addresses) == 1:
                by_name[name] = next(iter(addresses))
        entries, roots, debug_addresses = layout.parse_dwarf(binary)

        def remember(obj_name, entry):
            location = entry.attributes.get('DW_AT_location') or ''
            address = None
            absolute = re.search(r'DW_OP_addr (0x[0-9a-f]+)', location)
            indexed = re.search(r'DW_OP_addrx (0x[0-9a-f]+)', location)
            if absolute:
                address = int(absolute.group(1), 16)
            elif indexed and debug_addresses:
                index = int(indexed.group(1), 16)
                if index < len(debug_addresses):
                    address = debug_addresses[index]
            if address is None:
                return
            declaration = entries.get(entry.reference('DW_AT_specification') or entry.reference('DW_AT_abstract_origin'), entry)
            link = (declaration.text('DW_AT_linkage_name') if declaration is not None else None) or entry.text('DW_AT_linkage_name')
            if link:
                by_object[obj_name, '_' + link] = address
                return
            name = (declaration.text('DW_AT_name') if declaration is not None else None) or entry.text('DW_AT_name')
            function = function_linkage(entry, entries)
            if function is None and declaration is not None:
                function = function_linkage(declaration, entries)
            if name and function and function.startswith('_Z'):
                forms = [function]
                if 'C1E' in function or 'C2E' in function or 'D1E' in function or 'D2E' in function:
                    forms.append(function.replace('C1E', 'C2E').replace('C2E', 'C1E').replace('D1E', 'D2E').replace('D2E', 'D1E'))
                for form in forms:
                    by_object[obj_name, '__ZZ' + form[2:] + 'E' + str(len(name)) + name] = address
            elif name:
                by_object[obj_name, '_' + name] = address

        def walk(obj_name, entry):
            if entry.tag == 'DW_TAG_variable':
                remember(obj_name, entry)
            for child in entry.children:
                walk(obj_name, child)

        for unit in roots:
            if unit.tag != 'DW_TAG_compile_unit':
                continue
            source = unit.text('DW_AT_name') or unit.text('DW_AT_comp_dir') or ''
            obj_name = objects.get(Path(source).name)
            if obj_name:
                walk(obj_name, unit)
        for source, obj in source_objects(binary).items():
            for address, kind, name, _ in nm(obj):
                if kind.islower() and (obj.name, name) not in by_object and name in by_name:
                    by_object[obj.name, name] = by_name[name]
        return by_object, by_name, sections, guards

    def program_symbols(binary):
        for address, kind, name, source in nm(binary):
            if address:
                yield address, name, ''

    layout.source_objects, layout.symbols, layout.data_symbols = source_objects, symbols, data_symbols
    layout.sanitizer_global_sizes = global_sizes
    layout.Unit.__init__, layout.Unit.variable = init, variable_cached
    layout.linked_addresses, layout.program_symbols = linked_addresses, program_symbols
    layout.build_identity = lambda binary: hashlib.sha256(Path(binary).read_bytes()).digest()[:16]
