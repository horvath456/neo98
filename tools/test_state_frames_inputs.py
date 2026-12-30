#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A failed debug reader must not become a reusable callback-guard cache."""
import io
import shutil
from collections import Counter
from pathlib import Path
import subprocess
import tempfile
from types import SimpleNamespace
import unittest
import sys
from unittest.mock import patch

import sys
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
sys.path.insert(1, str(Path(__file__).resolve().parent))
import state_frames


class GuardInputs(unittest.TestCase):
    @unittest.skipUnless(sys.platform.startswith('linux'), 'ELF call instructions')
    def test_external_member_call_keeps_inline_caller(self):
        import neo98
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            (root / 'callee.cpp').write_text('struct Guest { int Call(int); }; int Guest::Call(int n) { return n+1; }\n')
            (root / 'caller.cpp').write_text('''
struct Guest { int Call(int); };
inline int Callback(Guest &g, int n) { return g.Call(n); }
int Invoke(Guest &g, int n) { return Callback(g,n)+3; }
int main(int argc, char **) { Guest g; return Invoke(g,argc); }
''')
            obj = root / 'caller.o'
            env = neo98.tool_environment()
            subprocess.run(['clang++','-O2','-g','-c',str(root/'caller.cpp'),'-o',str(obj)],env=env,check=True)
            binary = root / 'fixture'
            subprocess.run(['clang++','-O2','-g',str(obj),str(root/'callee.cpp'),'-o',str(binary)],env=env,check=True)
            with patch.object(state_frames,'CACHE',root):
                pairs = state_frames.instruction_calls(binary,[obj])
            names = state_frames.plain({n for pair in pairs for n in pair})
            self.assertTrue(any(names[a]=='Callback' and names[b]=='Guest::Call' for a,b in pairs), pairs)

    @unittest.skipUnless(shutil.which('ld64.lld'), 'a Mach-O linker')
    def test_macho_calls_keep_inline_caller_and_tail_jump(self):
        import neo98
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            (root / 'callee.cpp').write_text('struct Guest { int Call(int); }; int Guest::Call(int n) { return n+1; }\n')
            (root / 'caller.cpp').write_text('''
struct Guest { int Call(int); };
inline int Callback(Guest &g, int n) { return g.Call(n); }
int Invoke(Guest &g, int n) { return Callback(g,n)+3; }
int Tail(Guest &g, int n) { return g.Call(n); }
int main(int argc, char **) { Guest g; return Invoke(g,argc)+Tail(g,argc); }
''')
            env = neo98.tool_environment()
            target = '--target=arm64-apple-macos13'
            for name in ('caller', 'callee'):
                subprocess.run(['clang++',target,'-O2','-g','-c',str(root/f'{name}.cpp'),'-o',str(root/f'{name}.o')],
                               env=env,check=True)
            binary = root / 'fixture'
            subprocess.run(['ld64.lld','-arch','arm64','-platform_version','macos','13.0','13.0','-e','_main',
                            '-undefined','dynamic_lookup',str(root/'caller.o'),str(root/'callee.o'),'-o',str(binary)],
                           env=env,check=True)
            with patch.object(state_frames,'CACHE',root/'cache'):
                pairs = state_frames.instruction_calls(binary,[root/'caller.o'])
            names = state_frames.plain({n for pair in pairs for n in pair})
            found = Counter({(names[a],names[b]): n for (a,b),n in pairs.items()})
            self.assertEqual(found[('Callback','Guest::Call')], 2, pairs)
            self.assertEqual(found[('Tail','Guest::Call')], 2, pairs)
            self.assertEqual([path.suffix for path in (root/'cache').iterdir()], ['.pickle'])

    def test_arm64_is_held_to_its_own_reviewed_count(self):
        with tempfile.TemporaryDirectory() as folder:
            listing = Path(folder)/'frames.calls'
            listing.write_text('restart Known sites=1 llvm21=2 arm64=3 arm64-llvm19=4 # reviewed wait\n'
                               'restart Same sites=1 # the same everywhere\n')
            for machine, compiler, count, result in [
                    (None, 18, 1, 0), (None, 21, 2, 0), (None, 18, 3, 1), (None, 19, 4, 1),
                    ('arm64', 18, 3, 0), ('arm64', 19, 4, 0), ('arm64', 21, 3, 0),
                    ('arm64', 18, 1, 1), ('arm64', 19, 3, 1), ('arm64', 21, 2, 1), ('arm64', None, 3, 0)]:
                counts = Counter({('Known', state_frames.SUSPEND): count, ('Same', state_frames.SUSPEND): 1})
                with patch.object(state_frames,'LIST',listing), \
                     patch.object(state_frames,'compiler_of',return_value=compiler), \
                     patch.object(state_frames,'machine_of',return_value=machine), \
                     patch.object(state_frames,'graph',return_value=({state_frames.SUSPEND:{'Known','Same'}},counts)):
                    self.assertEqual(state_frames.check(Path('unused')), result, (machine, compiler, count))

    def test_processor_comes_from_the_program(self):
        with tempfile.TemporaryDirectory() as folder:
            program = Path(folder)/'program'
            for header, machine in [(b'\x7fELF' + bytes(14) + b'\xb7\x00', 'arm64'),
                                    (b'\x7fELF' + bytes(14) + b'\x3e\x00', None),
                                    (b'\xcf\xfa\xed\xfe' + bytes(16), None)]:
                program.write_bytes(header)
                self.assertEqual(state_frames.machine_of(program), machine)
            self.assertIsNone(state_frames.machine_of(Path(folder)/'missing'))

    def test_new_wait_and_changed_count_fail_the_guard(self):
        from collections import Counter
        with tempfile.TemporaryDirectory() as folder:
            listing = Path(folder)/'frames.calls'
            listing.write_text('restart Known sites=1 # reviewed wait\n')
            for callers, counts in [
                ({'Known'}, Counter({('Known',state_frames.SUSPEND):2})),
                ({'Known','New'}, Counter({('Known',state_frames.SUSPEND):1,('New',state_frames.SUSPEND):1})),
            ]:
                with patch.object(state_frames,'LIST',listing), \
                     patch.object(state_frames,'graph',return_value=({state_frames.SUSPEND:callers},counts)):
                    self.assertEqual(state_frames.check(Path('unused')),1)
    def test_each_compiler_is_held_to_its_own_reviewed_count(self):
        from collections import Counter
        with tempfile.TemporaryDirectory() as folder:
            listing = Path(folder)/'frames.calls'
            listing.write_text('restart Known sites=1 llvm21=2 # reviewed wait, LLVM 21 inlines it twice\n')
            with patch.object(state_frames,'LIST',listing):
                self.assertEqual(state_frames.read_list()['Known'], ('restart', 1, 1, {21: 2}))
            for compiler, count, result in [(18, 1, 0), (18, 2, 1), (21, 2, 0), (21, 1, 1), (None, 1, 0), (19, 1, 0)]:
                counts = Counter({('Known', state_frames.SUSPEND): count})
                with patch.object(state_frames,'LIST',listing), \
                     patch.object(state_frames,'compiler_of',return_value=compiler), \
                     patch.object(state_frames,'graph',return_value=({state_frames.SUSPEND:{'Known'}},counts)):
                    self.assertEqual(state_frames.check(Path('unused')), result, (compiler, count))
            listing.write_text('restart Known llvm21=2 # a compiler count alone\n')
            with patch.object(state_frames,'LIST',listing):
                with self.assertRaisesRegex(SystemExit, 'stands beside sites=N'):
                    state_frames.read_list()
            listing.write_text('restart Known sites=1 llvm21=two # not a number\n')
            with patch.object(state_frames,'LIST',listing):
                with self.assertRaisesRegex(SystemExit, 'invalid site count: two'):
                    state_frames.read_list()

    @unittest.skipUnless(sys.platform.startswith('linux'), 'the .comment section of an ELF program')
    def test_compiler_comes_from_the_program(self):
        import neo98
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            (root / 'main.cpp').write_text('int main() { return 0; }\n')
            env = neo98.tool_environment()
            subprocess.run(['clang++', '-O2', str(root / 'main.cpp'), '-o', str(root / 'fixture')], env=env, check=True)
            version = subprocess.run(['clang++', '--version'], env=env, capture_output=True, text=True).stdout
            import re
            self.assertEqual(state_frames.compiler_of(root / 'fixture'),
                             int(re.search(r'clang version (\d+)\.', version)[1]))
            self.assertIsNone(state_frames.compiler_of(root / 'main.cpp'))

    @unittest.skipUnless(sys.platform.startswith('linux'), 'the .comment section of an ELF program')
    def test_a_program_of_two_compilers_says_so(self):
        # An object of an older clang linked in (one that was not built
        # again when the compiler changed): the program names both, the
        # llvmNN= counts no longer apply, and the guard says why.
        import neo98
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            (root / 'main.cpp').write_text('int main() { return 0; }\n')
            (root / 'old.c').write_text('__asm__(".section .comment,\\"MS\\",@progbits,1\\n"\n'
                                        '        ".asciz \\"Ubuntu clang version 7.1.0\\"\\n.previous");\n')
            env = neo98.tool_environment()
            subprocess.run(['clang++', '-O2', str(root / 'main.cpp'), '-x', 'c', str(root / 'old.c'), '-o', str(root / 'fixture')],
                           env=env, check=True)
            versions = state_frames.compilers_of(root / 'fixture')
            self.assertEqual(len(versions), 2, versions)
            self.assertIn(7, versions)
            self.assertIsNone(state_frames.compiler_of(root / 'fixture'))
            listing = root / 'frames.calls'
            listing.write_text('restart Known sites=1 llvm21=2 # reviewed wait, LLVM 21 inlines it twice\n')
            for count, result in [(2, 1), (1, 0)]:
                counts = Counter({('Known', state_frames.SUSPEND): count})
                with patch.object(state_frames, 'LIST', listing), \
                        patch.object(state_frames, 'graph', return_value=({state_frames.SUSPEND: {'Known'}}, counts)), \
                        patch.object(sys, 'stderr', io.StringIO()) as said:
                    self.assertEqual(state_frames.check(root / 'fixture'), result, count)
                self.assertEqual('names clang ' + ' and '.join(map(str, sorted(versions))) in said.getvalue(), bool(result),
                                 said.getvalue())

    @unittest.skipUnless(sys.platform.startswith('linux') and shutil.which('wayland-scanner'), 'the Wayland protocols of the Linux host')
    def test_wayland_protocol_objects_are_of_the_host_compiler(self):
        # The media host links them; made by another clang they would name
        # a second compiler in the program (test above).
        import native_app
        import neo98
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            (root / 'main.cpp').write_text('int main() { return 0; }\n')
            subprocess.run(['clang++', '-O2', str(root / 'main.cpp'), '-o', str(root / 'fixture')],
                           env=neo98.tool_environment(), check=True)
            host = state_frames.compilers_of(root / 'fixture')
        _, server, client = native_app.wayland_protocols()
        self.assertTrue(server and client)
        for obj in {*server, *client}:
            self.assertEqual(state_frames.compilers_of(obj), host, obj)

    def test_failed_debug_reader_does_not_cache_partial_output(self):
        with tempfile.TemporaryDirectory() as folder:
            cache = Path(folder) / 'cache'
            process = SimpleNamespace(stdout=io.StringIO(''), wait=lambda: 9)
            with patch.object(state_frames, 'CACHE', cache), \
                    patch.object(state_frames.subprocess, 'Popen', return_value=process):
                with self.assertRaisesRegex(SystemExit, 'debug-info reader failed.*exit 9'):
                    state_frames.calls_of(Path(folder) / 'object.o')
            self.assertEqual(list(cache.iterdir()), [])

    def test_debug_names_demangle_on_every_platform(self):
        self.assertEqual(state_frames.plain({'_ZN3X8611Application4StepEv'}),
                         {'_ZN3X8611Application4StepEv': 'X86::Application::Step'})
        # A generic lambda with a parameter pack, which LLVM's demangler
        # does not read whole.
        packed = '_ZZN3X8611Application18CryptoProviderCallE7ApiNamePKjENK3$_2clIJjjEEEDajDpT_'
        self.assertEqual(state_frames.plain({packed}), {packed: 'X86::Application::CryptoProviderCall::lambda::call'})

    def test_failed_demangler_cannot_hide_functions(self):
        with patch.object(state_frames.subprocess, 'run',
                          side_effect=subprocess.CalledProcessError(7, ['c++filt'])):
            with self.assertRaises(subprocess.CalledProcessError):
                state_frames.plain({'_ZN3X8611Application4StepEv'})

    def test_duplicate_function_does_not_replace_reviewed_entry(self):
        with tempfile.TemporaryDirectory() as folder:
            listing = Path(folder) / 'frames.calls'
            listing.write_text('transient X86::Application::Example sites=1 # callback\n'
                               'resumable X86::Application::Example sites=2 # replacement\n')
            with patch.object(state_frames, 'LIST', listing):
                with self.assertRaisesRegex(SystemExit, 'duplicate function.*first listed on line 1'):
                    state_frames.read_list()


if __name__ == '__main__':
    unittest.main()
