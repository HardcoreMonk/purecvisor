#!/usr/bin/env python3
                          
                                                                                      
                                                                                             
                                                                                          
 
                      
                                                            
                                                                  
import re
import sys
from pathlib import Path

SOURCE = Path(__file__).resolve().parent.parent / "src/modules/network/network_manager.c"


def _body(text: str, name: str) -> str:
    match = re.search(rf"^[^\n]*\b{name}\s*\([^;{{]*\)\s*\{{", text, re.M)
    assert match, f"{name}() 가 없다"
    depth, start = 0, match.end() - 1
    for pos in range(start, len(text)):
        depth += {"{": 1, "}": -1}.get(text[pos], 0)
        if depth == 0:
            return re.sub(r"/\*.*?\*/|//[^\n]*", " ", text[start:pos], flags=re.S)
    raise AssertionError(f"{name}() 본문을 읽지 못했다")


def _before(body: str, first: str, then: str) -> bool:
    a, b = body.find(first), body.find(then)
    return 0 <= a < b


def violations(text: str) -> list[str]:
    out = []
    worker = _body(text, "network_delete_worker")
    guard = "pcv_network_delete_ownership_check_at(ctx->bridge_name, NULL, NULL, &error)"
    if not _before(worker, guard, "network_firewall_teardown("):
        out.append("delete: 소유 판정이 방화벽 제거보다 앞서야 한다")
    elif "return;" not in worker[worker.find(guard):worker.find("network_firewall_teardown(")]:
        out.append("delete: 소유 판정 실패는 바로 끝나야 한다")
    if "force" in worker:
        out.append("delete: 워커의 소유 판정은 force 를 보지 않는다")
    mode_set = _body(text, "handle_network_mode_set_request")
    check = "if (!pcv_network_bridge_has_record_at(br, NULL)) {"
    for mutation in ("network_dhcp_stop(", "network_firewall_setup_nat", "pcv_network_record_save("):
        if not _before(mode_set, check, mutation):
            out.append(f"mode_set: 기록 판정이 {mutation} 보다 앞서야 한다")
    create = _body(text, "network_create_worker")
    saved = "if (!record_ok) {"
    if saved not in create or "goto fail;" not in create[create.find(saved):create.find("g_task_return_boolean", create.find(saved))]:
        out.append("create: 기록 저장 실패는 생성을 실패시키고 되돌려야 한다")
    if 'if (!record_ok && g_strcmp0(ctx->mode, "bridge") == 0) {' not in create:
        out.append("create: bridge 모드는 기록 저장 실패를 생성 실패로 만들지 않는다(상태 파일이 소유 증거)")
    if not _before(mode_set, "g_hash_table_contains(g_net_inflight, br)", check):
        out.append("mode_set: 진행 중인 변경이 있으면 기록을 다시 쓰지 않는다")
    delete_at = _body(text, "pcv_network_bridge_delete_at")
    if not _before(delete_at, '"ip","link","delete"', "remove(meta_path)"):
        out.append("delete: 기록은 브리지 삭제가 끝난 뒤에 지운다")
    return out


def main() -> int:
    text = SOURCE.read_text(encoding="utf-8")
    found = violations(text)
    if found:
        for item in found:
            print(f"FAIL: {item}", file=sys.stderr)
        return 1
    mutants = {
        "삭제 판정 제거": ("pcv_network_delete_ownership_check_at(ctx->bridge_name, NULL, NULL, &error)", "TRUE"),
        "mode_set 판정 제거": ("if (!pcv_network_bridge_has_record_at(br, NULL)) {", "if (0) {"),
        "저장 실패 무시": ("if (!record_ok) {", "if (0 && !record_ok) {"),
        "bridge 모드 예외 제거": ('if (!record_ok && g_strcmp0(ctx->mode, "bridge") == 0) {', "if (0) {"),
        "mode_set 진행 확인 제거": ("gboolean mutating = g_hash_table_contains(g_net_inflight, br);", "gboolean mutating = FALSE;"),
    }
    for label, (old, new) in mutants.items():
        assert text.count(old) == 1, f"앵커 변경: {label}"
        if not violations(text.replace(old, new)):
            print(f"FAIL: 반사실을 놓쳤다: {label}", file=sys.stderr)
            return 1
    print("[PASS] network 소유 판정 배선")
    return 0


if __name__ == "__main__":
    sys.exit(main())
