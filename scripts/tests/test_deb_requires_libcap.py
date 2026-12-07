#!/usr/bin/env python3
                                                                                         
                                           
                                                                    
                              
                                                                        
import os
import re
import shlex
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


class DebRequiresLibcap(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.source = (ROOT / "packaging/deb/build-deb.sh").read_text()
        cls.temp = tempfile.TemporaryDirectory()
        base = Path(cls.temp.name)
        compiler = shlex.split(os.environ.get("CC", "cc"))
        programs = {"with": ("#include <sys/capability.h>\nint main(void){cap_t c=cap_get_proc();return !c||cap_free(c);}\n", ["-lcap"]),
                    "without": ("int main(void){return 0;}\n", [])}
        for name, (code, libs) in programs.items():
            (base / f"{name}.c").write_text(code)
            built = subprocess.run(compiler + ["-o", str(base / name), str(base / f"{name}.c")] + libs,
                                   capture_output=True, text=True)
            if built.returncode:
                                                                      
                cls.temp.cleanup()
                raise AssertionError("libcap 개발 패키지(libcap-dev)가 필요하다 — -lcap 링크 실패:\n" + built.stderr)

    @classmethod
    def tearDownClass(cls):
        cls.temp.cleanup()

    def check(self, name):
        function = re.search(r"^require_libcap\(\) \{\n.*?^\}$", self.source, re.S | re.M)
        self.assertIsNotNone(function, "build-deb.sh 에 require_libcap 이 있어야 한다")
        return subprocess.run(["bash", "-c", "set -euo pipefail\n" + function.group(0) + '\nrequire_libcap "$1"',
                               "bash", str(Path(self.temp.name) / name)], capture_output=True, text=True, timeout=30)

    def test_binary_linked_with_libcap_passes(self):
        self.assertEqual(self.check("with").returncode, 0)

    def test_binary_without_libcap_fails(self):
        result = self.check("without")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("libcap", result.stdout + result.stderr)

    def test_builder_calls_the_check_before_staging(self):
        call = re.search(r"^require_libcap bin/purecvisorsd$", self.source, re.M)
        self.assertIsNotNone(call)
        self.assertLess(call.start(), self.source.index('install -m755 bin/purecvisorsd'))


if __name__ == "__main__":
    unittest.main()
