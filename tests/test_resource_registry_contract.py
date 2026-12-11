#!/usr/bin/env python3
                                                                                          
                                                                                           
                                                                           
                                                                               
                                  
import re
import unittest
from pathlib import Path

SRC = Path(__file__).resolve().parents[1] / "src/modules/resource/resource_registry.c"


def code_only(text: str) -> str:
    text = re.sub(r"/\*.*?\*/", " ", text, flags=re.S)
    return re.sub(r"//[^\n]*", " ", text)


class ResourceRegistryIdentityContract(unittest.TestCase):
    def setUp(self):
        self.code = code_only(SRC.read_text())

    def test_identity_uses_fsid_and_birth_time(self):
        self.assertIn("fstatfs(", self.code)
        self.assertIn("STATX_BTIME", self.code)
        self.assertIn("O_PATH", self.code)

    def test_no_st_dev_only_identity(self):
                                                                                               
        self.assertNotRegex(self.code, r"\bst\.st_dev\b|\bst\.st_ino\b")
        self.assertNotRegex(self.code, r"\bstat\(\s*(canon|rp|row_ref|ref)\b")

    def test_match_compares_all_three(self):
        self.assertRegex(self.code, r"norm->dev == row_dev[^;]*norm->ino == row_ino[^;]*norm->gen == row_gen")


if __name__ == "__main__":
    unittest.main()
