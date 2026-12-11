#!/usr/bin/env python3
                                                                                      
 
                                                                                                                 
                                                                                                                     
                        
 
                          
                                                                              
                                                                                    
 
                                                                              
 
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def _read(rel: str) -> str:
    return (ROOT / rel).read_text(encoding="utf-8")


def ws_violations(srcs: dict[str, str]) -> list[str]:
    out = []
    for name, src in srcs.items():
        for m in re.finditer(r"pcv_ws_broadcast_job_complete(?:_mt)?\(", src):
            out.append(f"{name}: 행위자 범위 없는 WS 완료 방송 @{src.count(chr(10), 0, m.start()) + 1}")
        if "pcv_ws_broadcast_job_complete_scoped(" not in src:
            out.append(f"{name}: _scoped 방송이 없다")
    return out


def metrics_violations(src: str) -> list[str]:
    m = re.search(r'strstr\(l, "kind=\\"container\\""\)\)\s*\n\s*keep = r > 0 && pcv_vm_read_container_name_visible\(scope, vm\);', src)
    return [] if m else ["/metrics: 컨테이너 줄이 보이는 컨테이너 판정을 거치지 않는다"]


def processes_violations(src: str) -> list[str]:
    i = src.find("pcv_vm_read_filter_processes(")
    body = src[i:src.find("\n}\n", i)]
    j = body.find("pcv_vm_read_cgroup_container_name(")
    k = body.find("_proc_row_is_vm(row)")
    out = []
    if j < 0:
        out.append("processes: cgroup 기반 컨테이너 판정이 없다")
    elif re.search(r"_proc_row_is_container|\"container\"", body[:j]) :
        out.append("processes: 컨테이너 판정이 행 유형에 기댄다")
    if k < 0 or not (0 <= k < j):
        out.append("processes: VM 행 판정 뒤 컨테이너 판정 순서가 아니다")
    return out


def global_ws_violations(srcs: dict[str, str]) -> list[str]:
                                                                                   
    out = []
    for name, src in srcs.items():
        if name.endswith("src/api/ws_server.c"):
            continue
        for m in re.finditer(r"\bpcv_ws_broadcast_job_complete(?:_mt)?\s*\(", src):
            out.append(f"{name}: 범위 없는 방송 @{src.count(chr(10), 0, m.start()) + 1}")
    return out


def cgroup_forms_violations(src: str) -> list[str]:
                                                                          
    out = []
    for f in ("/lxc.payload.", "/lxc.monitor.", '"/lxc/"', "/purecvisor-lxc@"):
        if f not in src:
            out.append(f"판정 꼴 빠짐: {f}")
    return out


class ContainerChannelScopeContract(unittest.TestCase):
    def test_ws_no_unscoped_anywhere(self):
        srcs = {str(p.relative_to(ROOT)): p.read_text(encoding="utf-8") for p in (ROOT / "src").rglob("*.c")}
        self.assertEqual(global_ws_violations(srcs), [])
        k = "src/modules/dispatcher/handler_container.c"
        bad = dict(srcs, **{k: srcs[k].replace("pcv_ws_broadcast_job_complete_scoped(", "pcv_ws_broadcast_job_complete(", 1)})
        self.assertTrue(global_ws_violations(bad))

    def test_cgroup_forms(self):
        s = _read("src/modules/resource/vm_read_filter.c")
        self.assertEqual(cgroup_forms_violations(s), [])
        for f in ("/lxc.payload.", "/lxc.monitor."):
            self.assertTrue(cgroup_forms_violations(s.replace(f, "/x.")))

    def test_ws_actor_scope(self):
        srcs = {"handler_container.c": _read("src/modules/dispatcher/handler_container.c"),
                "handler_container_net.c": _read("src/modules/dispatcher/handler_container_net.c")}
        self.assertEqual(ws_violations(srcs), [])
        bad = dict(srcs, **{"handler_container.c": srcs["handler_container.c"].replace("pcv_ws_broadcast_job_complete_scoped(", "pcv_ws_broadcast_job_complete(", 1)})
        self.assertTrue(ws_violations(bad))

    def test_metrics_container_lines(self):
        s = _read("src/api/rest_public_render.c")
        self.assertEqual(metrics_violations(s), [])
        self.assertTrue(metrics_violations(s.replace("pcv_vm_read_container_name_visible(scope, vm)", "TRUE", 1)))

    def test_processes_by_cgroup(self):
        s = _read("src/modules/resource/vm_read_filter.c")
        self.assertEqual(processes_violations(s), [])
        i = s.rfind("pcv_vm_read_cgroup_container_name(")                        
        self.assertTrue(processes_violations(s[:i] + "x_name(" + s[i + len("pcv_vm_read_cgroup_container_name("):]))


if __name__ == "__main__":
    unittest.main()
