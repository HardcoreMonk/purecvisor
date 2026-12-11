#!/usr/bin/env python3
                          
                                                                                                       
                                                                                                       
                                                                                                                  
                                                                                                             
                                                                                 
 
                      
                                                                               
                                               
from __future__ import annotations

import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts" / "split"))
import c_blocks              

SNAP = ROOT / "src" / "modules" / "dispatcher" / "handler_snapshot.c"
OFFLOAD = ROOT / "src" / "modules" / "dispatcher" / "rpc_offload.c"
UNKNOWN_ERRORS = ("G_IO_ERROR_TIMED_OUT", "G_IO_ERROR_BUSY", "G_IO_ERROR_CANCELLED")


def _blocks(src: str) -> dict[str, str]:
    m = c_blocks.masked(src)
    return {b.name: m[b.body_open:b.body_close + 1] for b in c_blocks.scan(src)[0]}


def _brace_body(text: str, start: int) -> str | None:
                                                    
    i = text.find("{", start)
    if i < 0:
        return None
    depth = 0
    for j in range(i, len(text)):
        if text[j] == "{":
            depth += 1
        elif text[j] == "}":
            depth -= 1
            if depth == 0:
                return text[i:j + 1]
    return None


def probe_problems(src: str) -> list[str]:
    out: list[str] = []
    body = _blocks(src).get("_zfs_dataset_probe")
    if body is None:
        return ["_zfs_dataset_probe 함수 없음"]
    for name in UNKNOWN_ERRORS:
        if name not in body:
            out.append(f"_zfs_dataset_probe: {name} 를 UNKNOWN 으로 묶지 않는다")
    if "ZFS_DS_UNKNOWN" not in body:
        out.append("_zfs_dataset_probe: ZFS_DS_UNKNOWN 반환 없음")
    return out


def list_problems(src: str) -> list[str]:
    out: list[str] = []
    body = _blocks(src).get("handle_vm_snapshot_list")
    if body is None:
        return ["handle_vm_snapshot_list 함수 없음"]
    hit = re.search(r"if\s*\([^)]*ZFS_DS_UNKNOWN[^)]*\)", body)
    if not hit:
        return ["handle_vm_snapshot_list: UNKNOWN 분기 없음"]
    for tok in ("_libvirt_snapshot_list(", "pcv_audit_log(", "PCV_LOG_INFO("):
        pos = body.find(tok)
        if 0 <= pos < hit.start():
            out.append(f"UNKNOWN 분기가 {tok} 보다 뒤에 있다")
    branch = _brace_body(body, hit.end()) or ""
    if "pure_uds_server_send_response(" not in branch:
        out.append("UNKNOWN 분기에 pure_uds_server_send_response( 없음")
    if not re.search(r"\breturn\b", branch):
        out.append("UNKNOWN 분기에 return 없음")
    if "_libvirt_snapshot_list(" in branch:
        out.append("UNKNOWN 분기가 _libvirt_snapshot_list( 로 폴백한다")
    return out


def lane_problems(src: str) -> list[str]:
    m = re.search(r'\{\s*"vm\.snapshot\.list"\s*,\s*(PCV_OFFLOAD_LANE_\w+)\s*\}', src)
    if not m:
        return ["vm.snapshot.list 행 없음"]
    return [] if m.group(1) == "PCV_OFFLOAD_LANE_HOST_READ" else [f"vm.snapshot.list 레인 {m.group(1)}"]


class SnapshotListProbeContract(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.snap = SNAP.read_text(encoding="utf-8")
        cls.off = OFFLOAD.read_text(encoding="utf-8")

    def test_current_tree(self) -> None:
        self.assertEqual(probe_problems(self.snap), [])
        self.assertEqual(list_problems(self.snap), [])
        self.assertEqual(lane_problems(self.off), [])

    def test_probe_missing_busy_is_red(self) -> None:
        self.assertTrue(probe_problems(self.snap.replace("G_IO_ERROR_BUSY", "G_IO_ERROR_FAILED")))

    def test_unknown_branch_removed_is_red(self) -> None:
        self.assertTrue(list_problems(self.snap.replace("== ZFS_DS_UNKNOWN", "== ZFS_DS_PRESENT_X")))

    def test_unknown_branch_falls_back_is_red(self) -> None:
        body = _blocks(self.snap)["handle_vm_snapshot_list"]
        hit = re.search(r"if\s*\([^)]*ZFS_DS_UNKNOWN[^)]*\)\s*\{", body)
        self.assertTrue(hit, "분기 포맷 변경?")
        raw = self.snap
                                               
        m = re.search(r"if\s*\([^)]*ZFS_DS_UNKNOWN[^)]*\)\s*\{", raw)
        mutated = raw[:m.end()] + "\n_libvirt_snapshot_list(vm_id, rpc_id, server, connection);" + raw[m.end():]
        self.assertTrue(list_problems(mutated))

    def test_lane_reverted_is_red(self) -> None:
        old = self.off.replace('{ "vm.snapshot.list", PCV_OFFLOAD_LANE_HOST_READ }',
                               '{ "vm.snapshot.list", PCV_OFFLOAD_LANE_STORAGE_MUTATE }')
        self.assertNotEqual(old, self.off)
        self.assertTrue(lane_problems(old))


if __name__ == "__main__":
    unittest.main()
