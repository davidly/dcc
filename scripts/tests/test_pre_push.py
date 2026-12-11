import unittest
from unittest.mock import patch

from scripts import prepush


class CompilerSelectionTests(unittest.TestCase):
    def test_windows_compiler_uses_configured_path(self):
        with patch.object(prepush.shutil, 'which', return_value=r'C:\LLVM\bin\clang.exe') as which:
            compiler = prepush.select_c_compiler(system='nt', environment={'Path': r'C:\LLVM\bin'})

        which.assert_called_once_with('clang', path=r'C:\LLVM\bin')
        self.assertEqual(compiler, r'C:\LLVM\bin\clang.exe')

    def test_missing_requested_compiler_falls_back_to_installed_gcc(self):
        def which(candidate):
            return '/usr/bin/gcc' if candidate == 'gcc' else None

        with patch.object(prepush.shutil, 'which', side_effect=which):
            compiler = prepush.select_c_compiler(
                system='posix', environment={'CC': 'clang'})

        self.assertEqual(compiler, '/usr/bin/gcc')
