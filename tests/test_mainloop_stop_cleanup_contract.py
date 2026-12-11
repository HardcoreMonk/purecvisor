#!/usr/bin/env python3
                          
                                                                                                         
                                                  
                                                                               
                                                                   
 
                      
                                                                      
                         
                                
from __future__ import annotations

import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts" / "split"))
import c_blocks              


def body(src: str, name: str) -> str:
                                                      
    m = c_blocks.masked(src)
    for b in c_blocks.scan(src)[0]:
        if b.name == name:
            return m[b.body_open:b.body_close + 1]
    raise AssertionError(f"함수 없음: {name}")


def raw_body(src: str, name: str) -> str:
    for b in c_blocks.scan(src)[0]:
        if b.name == name:
            return src[b.body_open:b.body_close + 1]
    raise AssertionError(f"함수 없음: {name}")


def main_cleanup_problems(main_c: str) -> list[str]:
    b = body(main_c, "main")
    out = []
    if "g_object_unref(dispatcher)" not in b:
        out.append("main: g_object_unref(dispatcher)가 메인 스레드에 없다")
                                                                               
    if "pcv_virt_cleanup_gvir_conn" in b or "gvir_connection_" in b:
        out.append("main: GVirConnection 열기·정리(pcv_virt_cleanup_gvir_conn·gvir_connection_)가 되살아났다")
    if re.search(r"g_object_unref\(\s*conn\s*\)", b):
        out.append("main: g_object_unref(conn)을 메인에서 직접 부른다")
    if re.search(r"pcv_virt_cleanup_bounded\([^;]*dispatcher", b):
        out.append("main: dispatcher 해제를 도우미에 넘긴다(전역 pcv_disp_vm_manager와 경합)")
                                                                           
    m = re.search(r"virConnectPtr\s+(\w+)\s*=\s*virt_conn_pool_acquire\(\);\s*gboolean\s+libvirt_degraded\s*=\s*\(\s*\1\s*==\s*NULL\s*\);", b)
    if not m:
        out.append("main: 기동 판정이 virt_conn_pool_acquire() 결과로 libvirt_degraded를 정하지 않는다")
    else:
        probe = m.group(1)
        tail = b[m.end():m.end() + 400]
        if not re.search(r"if\s*\(\s*" + probe + r"\s*\)\s*\{\s*virt_conn_pool_release\(\s*" + probe + r"\s*\);", tail):
            out.append("main: 기동 판정 연결을 성공 시 virt_conn_pool_release로 돌려주지 않는다(풀 용량 영구 누수)")
        if "libvirt connection pool unavailable at startup" not in raw_body(main_c, "main"):
            out.append("main: 기동 판정 실패 경고(libvirt connection pool unavailable at startup)가 없다")
    return out


def conn_fn_problems(open_c: str) -> list[str]:
    if "_cleanup_gvir_conn" in open_c:
        return ["pcv_virt_open.c에 _cleanup_gvir_conn이 되살아났다(VM-MANAGER-GVIR-UNUSED)"]
    return []


def pool_close_problems(pool_c: str) -> list[str]:
    out = []
    fn = body(pool_c, "_pool_close_idle")
    for token in ("g_pool", "g_mutex", "g_cond", "g_queue", "cb_"):
        if token in fn:
            out.append(f"_pool_close_idle가 {token}를 만진다(포기 뒤 g_mutex_clear와 겹친다)")
    sd = body(pool_c, "virt_conn_pool_shutdown")
    if "pcv_virt_cleanup_bounded" not in sd:
        out.append("virt_conn_pool_shutdown이 닫기 상한을 거치지 않는다")
    if "pool_ops()->close" in sd:
        out.append("virt_conn_pool_shutdown이 닫기를 메인에서 직접 부른다")
    return out


def vm_list_problems(lifecycle_c: str) -> list[str]:
    out = []
    raw = raw_body(lifecycle_c, "vm_list_worker")
    masked = body(lifecycle_c, "vm_list_worker")
    i_free = masked.rfind("free(domains)")
    i_alive = masked.find("virConnectIsAlive(conn) != 1")
    if i_alive < 0 or i_alive < i_free:
        return ["vm_list_worker: 순회 끝(free(domains) 뒤) virConnectIsAlive 판정이 없다"]
    tail = raw[i_alive:]
    if "Failed to list domains." not in tail[:tail.find("return;") + 7]:
        out.append("vm_list_worker: 끊김 분기가 'Failed to list domains.'로 답하지 않는다")
    branch = masked[i_alive:masked.find("return;", i_alive)]
    if "json_array_unref(array)" not in branch or "virt_conn_pool_release(conn)" not in branch:
        out.append("vm_list_worker: 끊김 분기가 배열이나 연결을 놓지 않는다")
    loop = masked[masked.find("for (int i = 0; i < ret; i++)"):i_free]
    if re.search(r"virGetLastError|virConnGetLastError|VIR_ERR_", loop):
        out.append("vm_list_worker: 도메인별 오류 코드로 전체를 실패시킨다")
    if "continue;" not in loop:
        out.append("vm_list_worker: 도메인별 건너뜀이 사라졌다(지워진 VM 하나로 목록이 실패한다)")
    return out


class StopCleanupContract(unittest.TestCase):
    main_c = (ROOT / "src/main.c").read_text()
    open_c = (ROOT / "src/modules/virt/pcv_virt_open.c").read_text()
    pool_c = (ROOT / "src/modules/virt/virt_conn_pool.c").read_text()
    list_c = (ROOT / "src/modules/dispatcher/handler_vm_lifecycle.c").read_text()

    def test_main_keeps_dispatcher_on_main_and_has_no_gvir_conn(self):
        self.assertEqual(main_cleanup_problems(self.main_c), [])
        self.assertTrue(main_cleanup_problems(self.main_c.replace(
            "g_object_unref(dispatcher);", "g_object_unref(dispatcher); pcv_virt_cleanup_gvir_conn(conn);")))
        self.assertTrue(main_cleanup_problems(self.main_c.replace("g_object_unref(dispatcher);", "(void)dispatcher;")))
                                                
        self.assertTrue(main_cleanup_problems(self.main_c.replace("virt_conn_pool_release(probe);", "(void)probe;", 1)))
        self.assertTrue(main_cleanup_problems(self.main_c.replace("libvirt connection pool unavailable at startup", "x", 1)))

    def test_conn_cleanup_fn_is_gone(self):
        self.assertEqual(conn_fn_problems(self.open_c), [])
        self.assertTrue(conn_fn_problems(self.open_c + "\nstatic gpointer _cleanup_gvir_conn(gpointer data) { return data; }\n"))

    def test_pool_close_fn_stays_off_pool_state(self):
        self.assertEqual(pool_close_problems(self.pool_c), [])
        self.assertTrue(pool_close_problems(self.pool_c.replace("    g_ptr_array_free(conns, TRUE);\n    return NULL;",
                                                                "    g_ptr_array_free(conns, TRUE);\n    g_pool.total = 0;\n    return NULL;")))
        self.assertTrue(pool_close_problems(self.pool_c.replace(
            'pcv_virt_cleanup_bounded("conn pool", _pool_close_idle, conns, PCV_VIRT_CLEANUP_TIMEOUT_SEC);',
            "_pool_close_idle(conns);")))

    def test_vm_list_rejects_partial_list_only_on_lost_connection(self):
        self.assertEqual(vm_list_problems(self.list_c), [])
        self.assertTrue(vm_list_problems(self.list_c.replace("if (virConnectIsAlive(conn) != 1) {", "if (FALSE) {")))
        self.assertTrue(vm_list_problems(self.list_c.replace(
            "        if (virDomainGetInfo(domains[i], &info) < 0) {",
            "        if (virDomainGetInfo(domains[i], &info) < 0 && virGetLastErrorCode() != VIR_ERR_NO_DOMAIN) { abort();\n"
            "        }\n        if (virDomainGetInfo(domains[i], &info) < 0) {")))


if __name__ == "__main__":
    unittest.main()
