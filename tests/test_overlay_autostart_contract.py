#!/usr/bin/env python3
                                                                                                                  
                                                                                     
                                                                                 
                                                                              
                                                                                  
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def strip_comments(text: str) -> str:
    return re.sub(r"/\*.*?\*/|//[^\n]*", lambda m: re.sub(r"[^\n]", " ", m[0]), text, flags=re.S)


def body(text: str, signature: str) -> str:
    start = text.index(signature)
    open_brace = text.index("{", start)
    depth = 0
    for i in range(open_brace, len(text)):
        depth += (text[i] == "{") - (text[i] == "}")
        if depth == 0:
            return text[open_brace:i + 1]
    raise AssertionError(f"unterminated: {signature}")


class OverlayAutostartContract(unittest.TestCase):
    def test_autostart_refuses_only_enabling_overlay_vm(self):
        src = strip_comments((ROOT / "src/modules/dispatcher/handler_vm_admin.c").read_text())
        fn = body(src, "void handle_vm_autostart(JsonObject *params")
        guard = re.search(r"if \(has_enable && want_enable && pcv_vm_overlay_meta_state\(dom\) != PCV_OVERLAY_META_NONE\)", fn)
        self.assertIsNotNone(guard, "켜는 요청(want_enable)만, 메타데이터가 있는 VM 에서 거절해야 한다")
        self.assertLess(guard.start(), fn.index("virDomainSetAutostart"), "거절은 설정 변경보다 앞서야 한다")
        refusal = fn[guard.start():fn.index("virDomainSetAutostart")]
        self.assertIn("PURE_RPC_ERR_CONFLICT", refusal, "기존 거절 코드를 재사용한다(새 코드 없음)")
        self.assertIn("virDomainFree(dom)", refusal)
        self.assertIn("virt_conn_pool_release(conn)", refusal)

    def test_boot_guard_runs_inside_ovl5_only_with_endpoint_list(self):
        src = strip_comments((ROOT / "src/main.c").read_text())
        self.assertIn("pcv_vm_overlay_wired_member_vms(NULL)", src)
                                               
        self.assertRegex(src, r"if \(nm && wired\) \(void\)pcv_vm_overlay_boot_guard\(doms\[i\], nm, wired\);")
                                         
        self.assertLess(src.index("pcv_vm_overlay_boot_guard("), src.index("pcv_tenant_overlay_reconcile_mesh(&mesh_err)"))
                              
        loop = src[src.index("pcv_vm_overlay_wired_member_vms(NULL)"):]
        self.assertLess(loop.index("pcv_vm_overlay_boot_guard("), loop.index("virDomainFree(doms[i])"))

    def test_autostart_route_is_offloaded(self):
                                                                                                    
        table = (ROOT / "src/modules/dispatcher/rpc_offload.c").read_text()
        self.assertRegex(table, r'\{\s*"vm\.autostart"\s*,\s*PCV_OFFLOAD_LANE_VM_DEVICE_MUTATE\s*\}')

    def test_boot_guard_stops_and_reap_is_separate(self):
        src = strip_comments((ROOT / "src/modules/virt/vm_overlay_boot.c").read_text())
        guard = body(src, "pcv_vm_overlay_boot_guard(virDomainPtr dom")
        self.assertLess(guard.index("pcv_vm_overlay_meta_state(dom)"), guard.index("virDomainDestroy(dom)"))
        self.assertIn("PCV_OVERLAY_BOOT_STOP", guard)
                                                                              
        self.assertNotIn("on_vm_gone", guard)
        reap = body(src, "pcv_vm_overlay_reap_unwired_running(GHashTable *running")
        self.assertIn("pcv_tenant_overlay_on_vm_gone(vm)", reap)
        self.assertIn("g_hash_table_contains(running, vm)", reap)
        self.assertIn("g_hash_table_contains(wired, vm)", reap)
                                                   
        overlay = (ROOT / "src/modules/network/tenant_overlay.c").read_text()
        self.assertNotIn("virDomain", strip_comments(overlay))

    def test_reap_runs_after_domain_loop_only_with_endpoint_list(self):
        main = strip_comments((ROOT / "src/main.c").read_text())
        m = re.search(r"if \(wired\) \{ \(void\)pcv_vm_overlay_reap_unwired_running\(running, wired\);", main)
        self.assertIsNotNone(m, "목록이 있을 때만(wired != NULL) 회수한다")
        self.assertLess(main.index("pcv_vm_overlay_boot_guard("), m.start())
        self.assertLess(m.start(), main.index("pcv_tenant_overlay_reconcile_mesh(&mesh_err)"))

    def test_autostart_refuses_unreadable_metadata_too(self):
        src = strip_comments((ROOT / "src/modules/dispatcher/handler_vm_admin.c").read_text())
        self.assertIn("pcv_vm_overlay_meta_state(dom) != PCV_OVERLAY_META_NONE", src)

if __name__ == "__main__":
    unittest.main()
