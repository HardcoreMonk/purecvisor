#!/usr/bin/env python3
                                                                                       
 
                                                                                           
                                                                                                            
                                                                                                    
                                                 
 
                          
                                                                                                        
 
                                                                       
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def _read(rel: str) -> str:
    return (ROOT / rel).read_text(encoding="utf-8")


def _fn(src: str, name: str) -> str:
    m = re.search(r"^%s\(" % re.escape(name), src, re.M)
    assert m, f"함수 없음: {name}"
    end = src.find("\n}\n", m.start())
    return src[m.start():end]


def key_violations(poll_src: str) -> list[str]:
    out = []
    canon = _fn(poll_src, "_poll_canon_append")
    if re.search(r"_pcv|caller|g_str_has_prefix\s*\(\s*\w+\s*,\s*\"_", canon):
        out.append("정규화가 신원 키를 거른다")
    sub = _fn(poll_src, "pcv_poll_async_submit")
    if not re.search(r"canon\s*=\s*_poll_canon_params\(\s*params\s*\)", sub):
        out.append("키가 params 전체의 정규형이 아니다")
    if not re.search(r'key\s*=\s*g_strdup_printf\(\s*"%s\\x1f%s"\s*,\s*method\s*,\s*canon\s*\)', sub):
        out.append("키가 메서드 + 정규 params 가 아니다")
    return out


def list_worker_violations(handler_src: str) -> list[str]:
    out = []
    comp = _fn(handler_src, "pcv_container_list_compute")
    f = comp.find("pcv_container_rows_filter_visible(")
    pg = comp.find("pg_limit > 0")
    ci = comp.find("pcv_res_caller_init(&rc, params, NULL)")
    if min(f, pg, ci) < 0 or not (ci < f < pg):
        out.append("워커: 호출자 해석 → 거르기 → 페이지 자르기 순서가 아니다")
    if "pcv_poll_async_submit(\"container.list\"" not in _fn(handler_src, "handle_container_list"):
        out.append("container.list 가 폴링 실행기로 접수되지 않는다")
    return out


class ContainerReadScopeContract(unittest.TestCase):
    def test_shared_key_keeps_identity(self):
        p = _read("src/modules/dispatcher/poll_async.c")
        self.assertEqual(key_violations(p), [])
                                    
        canon = _fn(p, "_poll_canon_append")
        bad = p.replace(canon, canon + '\n    /* if (g_str_has_prefix(k, "_pcv_caller")) continue; */', 1)
        self.assertTrue(key_violations(bad))

    def test_list_worker_filters_before_paging(self):
        h = _read("src/modules/dispatcher/handler_container.c")
        self.assertEqual(list_worker_violations(h), [])
                                        
        bad = h.replace("pcv_container_rows_filter_visible(arr, scope, pcv_lxc_read_owner);", "", 1)
        self.assertNotEqual(bad, h)
        self.assertTrue(list_worker_violations(bad))


POLICY = "src/api/dispatcher_policy.c"
OWNER_SCOPE = "src/api/dispatcher_owner_scope.c"
DISPATCHER = "src/api/dispatcher.c"
OFFLOAD = "src/modules/dispatcher/rpc_offload.c"
VOLUME = "src/modules/dispatcher/handler_container_volume.c"
                                                                                                         
EXEMPT = {"container.list", "container.create"}


def _fn_body(src: str, name: str) -> str:
    m = re.search(r"^%s\(" % re.escape(name), src, re.M)
    assert m, f"함수 없음: {name}"
    return src[m.start():src.find("\n}\n", m.start())]


def _read_table(policy: str) -> set[str]:
    m = re.search(r"k_container_read_methods\[\]\s*=\s*\{(.*?)\};", policy, re.S)
    return set(re.findall(r'"(container\.[a-z_.]+)"', m.group(1))) if m else set()


def classification_violations(policy: str, owner_scope: str) -> list[str]:
                                                                                                
    graded = {m: int(g) for m, g in re.findall(r'\{\s*"(container\.[a-z_.]+)"\s*,\s*([0-9])\s*\}', policy)}
    read = _read_table(policy)
    ops = set(re.findall(r'"(container\.[a-z_.]+)"', _fn_body(owner_scope, "pcv_disp_container_method_requires_owner_scope")))
    out = []
    for m, g in sorted(graded.items()):
        if g > 1:
            continue
        n = (m in read) + (m in ops) + (m in EXEMPT)
        if n != 1:
            out.append(f"{m}(등급 {g}): 읽기 표·조작 범위·면제 중 {n}곳에 있다(정확히 한 곳이어야 한다)")
    if not read:
        out.append("컨테이너 읽기 표를 읽지 못했다")
    return out


def never_on_main_violations(policy: str, offload: str) -> list[str]:
                                                                                      
    pre = _fn_body(policy, "pcv_disp_container_read_needs_precheck")
    out = []
    for m in sorted(_read_table(policy)):
        in_pre = m != "container.volume.list" and 'g_strcmp0(method, "container.volume.list") != 0' in pre
        in_lane = re.search(r'\{\s*"%s"\s*,\s*PCV_OFFLOAD_LANE_' % re.escape(m), offload) is not None
        if not (in_pre or in_lane):
            out.append(f"{m}: 사전 검사 집합도 레인 표도 아니다")
    if re.search(r'\{\s*"container\.(metrics|nic\.list|snapshot\.list|health\.get)"\s*,\s*PCV_OFFLOAD_LANE_', offload):
        out.append("사전 검사 이어받기 메서드가 레인 표에도 있다(처리기가 레인에서 돈다)")
    return out


def owner_check_violations(disp: str) -> list[str]:
    b = _fn_body(disp, "_dispatch_owner_check")
    adm = re.search(r"if\s*\(\s*caller_role\s*>=\s*PCV_ROLE_ADMIN\s*\)\s*return\s+TRUE\s*;", b)
    ctr = re.search(r"if\s*\(\s*pcv_disp_container_method_is_read\(\s*method\s*\)\s*\)\s*\{[^}]*?allowed\s*=\s*pcv_disp_container_read_allowed\(\s*method\s*,\s*params\s*,\s*connection\s*,\s*&deny_message\s*\)", b, re.S)
    vm = b.find("pcv_disp_vm_method_is_read(method)")
    if not adm or not ctr or vm < 0 or not (adm.start() < ctr.start() < vm):
        return ["_dispatch_owner_check: ADMIN 통과 → 컨테이너 읽기 판정 → VM 읽기 판정 순서가 아니다"]
    return []


def volume_violations(vol: str) -> list[str]:
    b = _fn_body(vol, "handle_container_volume_list")
    out = []
    if not re.search(r"keep_host\s*=\s*pcv_disp_dispatcher_caller_role\(\s*params\s*,\s*conn\s*\)\s*>=\s*PCV_ROLE_ADMIN", b):
        out.append("volume.list: keep_host 가 호출자 등급(>= ADMIN)에서 나오지 않는다")
    if not re.search(r"pcv_container_volume_row_json\([^;]*keep_host\)", b):
        out.append("volume.list: keep_host 가 행 조립에 전달되지 않는다")
    return out


class ContainerReadCallSites(unittest.TestCase):
    def test_classification(self):
        pol, own = _read(POLICY), _read(OWNER_SCOPE)
        self.assertEqual(classification_violations(pol, own), [])
                                                                    
        bad = pol.replace('    { "container.list",            0 },', '    { "container.list",            0 },\n    { "container.newread",         0 },', 1)
        self.assertNotEqual(bad, pol)
        self.assertTrue(classification_violations(bad, own))
                                                
        bad = pol.replace('"container.metrics", "container.nic.list", ', '"container.metrics", ', 1)
        self.assertNotEqual(bad, pol)
        self.assertTrue(classification_violations(bad, own))

    def test_read_methods_never_on_main(self):
        pol, off = _read(POLICY), _read(OFFLOAD)
        self.assertEqual(never_on_main_violations(pol, off), [])
                                                   
        cut = re.sub(r'\s*\{ "container\.volume\.list", PCV_OFFLOAD_LANE_HOST_READ \},', "", off, count=1)
        self.assertNotEqual(cut, off)
        self.assertTrue(never_on_main_violations(pol, cut))

    def test_owner_check_container_branch(self):
        d = _read(DISPATCHER)
        self.assertEqual(owner_check_violations(d), [])
                                       
        bad = d.replace("if (pcv_disp_container_method_is_read(method)) {", "if (FALSE) {", 1)
        self.assertNotEqual(bad, d)
        self.assertTrue(owner_check_violations(bad))

    def test_volume_host_path_from_role(self):
        v = _read(VOLUME)
        self.assertEqual(volume_violations(v), [])
                                           
        bad = v.replace("keep_host = pcv_disp_dispatcher_caller_role(params, conn) >= PCV_ROLE_ADMIN;", "keep_host = TRUE;", 1)
        self.assertNotEqual(bad, v)
        self.assertTrue(volume_violations(bad))

    def test_list_worker_order_counterfactuals(self):
        h = _read("src/modules/dispatcher/handler_container.c")
        call = "pcv_container_rows_filter_visible(arr, scope, pcv_lxc_read_owner);"
        tail = "    JsonNode *result_node = json_node_new(JSON_NODE_ARRAY);"
                                    
        self.assertTrue(list_worker_violations(h.replace(call, "", 1)))
                                           
        bad = h.replace(call, "", 1).replace(tail, "    " + call + "\n" + tail, 1)
        self.assertNotEqual(bad, h)
        self.assertTrue(list_worker_violations(bad))


if __name__ == "__main__":
    unittest.main()
