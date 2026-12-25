"""The screens file parser, built with the host compiler."""
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class ScreensTests(unittest.TestCase):
    def test_parser(self):
        with tempfile.TemporaryDirectory() as t:
            program = Path(t) / 'screens.exe'
            subprocess.run(['gcc', '-std=gnu99', '-O1', '-Wall', '-Wextra', '-Werror', '-Iinclude',
                            'src/screens.c', 'tests/test_screens.c', '-o', str(program)], cwd=ROOT, check=True)
            subprocess.run([str(program)], check=True, stdout=subprocess.DEVNULL)


if __name__ == '__main__':
    unittest.main()
