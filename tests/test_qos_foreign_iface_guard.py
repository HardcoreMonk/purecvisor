#!/usr/bin/env python3
                                                                                           
                                                                             
                                                                       
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
MANAGER = ROOT / "src/modules/network/network_manager.c"
QOS = ROOT / "src/modules/network/pcv_qos.c"
METADATA = ROOT / "src/modules/virt/vm_metadata.c"
RECORD = ROOT / "src/modules/network/network_record.c"


def body(text: str, name: str) -> str:
    m = re.search(r"^%s\(" % re.escape(name), text, re.M)
    if not m:
        m = re.search(r"\b%s\(JsonObject" % re.escape(name), text)
    assert m, name
    start = text.index("{", m.start())
    depth = 0
    for i in range(start, len(text)):
        depth += {"{": 1, "}": -1}.get(text[i], 0)
        if depth == 0:
            return text[start:i]
    raise AssertionError(name)


def violations(manager: str, qos: str) -> list[str]:
    out = []
    for name, guard, first_tc in (("handle_network_qos_set", "pcv_network_qos_refuse_foreign_iface(", '"tc"'),
                                  ("handle_network_qos_remove", "pcv_network_qos_refuse_remove(", '"tc"')):
        b = body(manager, name)
        m = re.search(r"if \((?:!auto_iface && )?" + re.escape(guard), b)
        g, t = (m.start() if m else -1), b.find(first_tc)
        if g < 0 or not g < t:
            out.append(f"{name}: 제품 인터페이스 확인이 tc 실행보다 앞서야 한다")
    recon = body(qos, "pcv_qos_reconcile")
    if "pcv_qos_sweep_tenant_classes(keep)" not in recon:
        out.append("reconcile: 빈 테넌트 interior 클래스를 걷어야 한다")
    if "pcv_qos_expected_ifaces_remember(expected_entries);" not in recon:
        out.append("reconcile: 실행 중 VM 인터페이스를 기억해야 qos.* 가 VM 인터페이스를 받는다")
    keep = body(qos, "_qos_tenant_keep")
    for needle in ("g_ptr_array_add(tracked, g_strdup(k));", "((PcvQosExpectedEntry *)g_ptr_array_index(expected, i))->tenant"):
        if needle not in keep:
            out.append(f"테넌트 클래스 청소: {needle} 로 살아 있는 테넌트를 지켜야 한다")
    return out


def main() -> int:
    manager, qos = MANAGER.read_text(encoding="utf-8"), QOS.read_text(encoding="utf-8")
    found = violations(manager, qos)
    if "pcv_qos_vm_ifaces_note(vm_name, ifaces);" not in METADATA.read_text(encoding="utf-8"):
        found.append("QoS 파생: VM 의 인터페이스 전부를 기억해야 qos.* 가 둘째 NIC 도 받는다")
    record = RECORD.read_text(encoding="utf-8")
    gate = record[record.index("\npcv_network_qos_refuse_remove("):]
    order = [gate.find(n) for n in ("pcv_validate_iface_name(iface)", "pcv_network_qos_rules_has(iface, direction)",
                                    "return pcv_network_qos_refuse_foreign_iface(")]
    if min(order) < 0 or order != sorted(order):
        found.append("qos.remove 관문: 이름 검사 → 저장 규칙 → 제품 판정 순서여야 한다")
    if found:
        for item in found:
            print(f"FAIL: {item}", file=sys.stderr)
        return 1
    mutants = {
        "set 확인 제거": (manager, "if (!auto_iface && pcv_network_qos_refuse_foreign_iface(", "if (0 && pcv_network_qos_refuse_foreign_iface("),
        "remove 확인 제거": (manager, "    if (pcv_network_qos_refuse_remove(iface, direction, rpc_id, server, connection)) return;\n", ""),
        "테넌트 청소 제거": (qos, "    failures += pcv_qos_sweep_tenant_classes(keep);", "    (void)keep;"),
        "인터페이스 기억 제거": (qos, "    pcv_qos_expected_ifaces_remember(expected_entries);\n", ""),
        "추적 중 테넌트 보호 제거": (qos, "g_ptr_array_add(tracked, g_strdup(k));", "(void)k;"),
    }
    for label, (text, old, new) in mutants.items():
        assert text.count(old) == 1, f"앵커 변경: {label}"
        m2, q2 = (text.replace(old, new), qos) if text is manager else (manager, text.replace(old, new))
        if not violations(m2, q2):
            print(f"FAIL: 반사실을 놓쳤다: {label}", file=sys.stderr)
            return 1
    print("[PASS] qos 남의 인터페이스 거부·빈 테넌트 클래스 청소 배선")
    return 0


if __name__ == "__main__":
    sys.exit(main())
