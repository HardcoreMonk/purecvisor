#!/usr/bin/env python3
                          
                                                                         
                                                                                 
                                                                                                  
 
                      
                                                
                                                                             
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT / "src/modules/network/network_ovs_delete.c"
HANDLER = "handle_network_ovs_delete_request"


def _code(text: str) -> str:
    return re.sub(r"/\*.*?\*/|//[^\n]*", " ", text, flags=re.S)


def _block(text: str, start: int) -> str:
    depth = 0
    for pos in range(start, len(text)):
        depth += {"{": 1, "}": -1}.get(text[pos], 0)
        if depth == 0:
            return text[start:pos + 1]
    raise AssertionError("블록 끝을 찾지 못했다")


def _guard_returns(body: str, head: str) -> bool:
    at = body.find(head)
    return at >= 0 and "return;" in _block(body, at + len(head) - 1)


def violations(text: str) -> list[str]:
    code = _code(text)
    match = re.search(rf"^void {HANDLER}\([^;{{]*\)\s*\{{", code, re.M)
    if not match:
        return ["처리기 정의가 없다"]
    body = _block(code, match.end() - 1)
    out = []
    judge = body.find("pcv_network_ovs_delete_judge(rows, br, &owner_condition)")
    delete = body.find('"del-br"')
    if not 0 <= judge < delete:
        out.append("S1: 소유 판정이 del-br 보다 앞서야 한다")
    for verdict in ("UNREADABLE", "REFUSED", "OVERLAY"):
        if not _guard_returns(body, f"if (verdict == PCV_OVS_DELETE_{verdict}) {{"):
            out.append(f"S2: {verdict} 는 바로 끝나야 한다")
    if not _guard_returns(body, "if (!pcv_spawn_sync(find_argv, &rows, NULL, &error)) {"):
        out.append("S2: 소유 조회 실패는 바로 끝나야 한다")
    head = "if (verdict == PCV_OVS_DELETE_ABSENT) {"
    at = body.find(head)
    absent = _block(body, at + len(head) - 1) if at >= 0 else ""
    if '"list-br"' not in absent:
        out.append("S3: 행이 없으면 list-br 로 실제 부재를 확인해야 한다")
    if not _guard_returns(absent, "if (!pcv_spawn_sync(list_argv, &listing, NULL, &error) || !listing) {"):
        out.append("S3: list-br 실패는 바로 끝나야 한다")
    if not _guard_returns(absent, "if (g_strv_contains((const gchar *const *)names, br)) {"):
        out.append("S3: list-br 에 있는 이름은 거절해야 한다")
    for name, tail in (("find_argv", '"--format=json", "--columns=name,external_ids",'),
                       ("list_argv", '"list-br", NULL'), ("ports_argv", '"list-ports", br, NULL')):
        if not re.search(rf'{name}\[\] = \{{"ovs-vsctl", "--timeout=5", {re.escape(tail)}', body):
            out.append(f"S7: {name} 에 --timeout=5 가 있어야 한다")
    names_guard = "if (!pcv_validate_bridge_name(br) || br[0] == '-') {"
    if not (_guard_returns(body, names_guard) and body.find(names_guard) < body.find("pcv_spawn_sync(")):
        out.append("S8: 이름 검증(앞의 '-' 거부 포함)이 외부 명령보다 앞서야 한다")
    if not _guard_returns(body, "if (!pcv_spawn_sync(delete_argv, NULL, NULL, &error)) {"):
        out.append("S9: 삭제 실패는 성공으로 답하지 않는다")
    head = "if (verdict == PCV_OVS_DELETE_OWNED) {"
    at = body.find(head)
    owned = _block(body, at + len(head) - 1) if at >= 0 else ""
    if body.count('"del-br"') != 1 or '"del-br"' not in owned:
        out.append("S3: del-br 는 OWNED 갈래 안에만 있어야 한다(부재는 삭제 없이 성공)")
    if not re.search(r'delete_argv\[\] = \{"ovs-vsctl", "--timeout=5", "--", "wait-until", "Bridge", br, owner_condition,'
                     r'\s*"--", "del-br", br, NULL\}', body):
        out.append("S4: 삭제는 표지를 wait-until 로 확인하는 한 트랜잭션이어야 한다")
    ports = owned.find('"list-ports"')
    if not 0 <= ports < owned.find('"del-br"'):
        out.append("S5: 포트 확인이 del-br 보다 앞서야 한다")
    if not _guard_returns(owned, "if (!pcv_spawn_sync(ports_argv, &ports, NULL, &error)) {"):
        out.append("S5: 포트 조회 실패는 바로 끝나야 한다")
    if not _guard_returns(owned, "if (!ports || *g_strstrip(ports)) {"):
        out.append("S5: 포트가 있으면 바로 끝나야 한다")
    return out


def wiring_violations() -> list[str]:
    out = []
    defined = [p.name for p in (ROOT / "src").rglob("*.c")
               if re.search(rf"^void {HANDLER}\(", p.read_text(encoding="utf-8"), re.M)]
    if defined != [SOURCE.name]:
        out.append(f"S6: 처리기 정의는 {SOURCE.name} 한 곳이어야 한다: {defined}")
    dispatcher = (ROOT / "src/api/dispatcher.c").read_text(encoding="utf-8")
    if not re.search(rf'"network\.ovs\.delete",\s*\(gpointer\){HANDLER}\)', dispatcher):
        out.append("S6: network.ovs.delete 라우트가 처리기를 가리켜야 한다")
    return out


def main() -> int:
    text = SOURCE.read_text(encoding="utf-8")
    found = violations(text) + wiring_violations()
    if found:
        for item in found:
            print(f"FAIL: {item}", file=sys.stderr)
        return 1
    judge = "pcv_network_ovs_delete_judge(rows, br, &owner_condition)"
    mutants = {
        "판정 제거": (judge, "PCV_OVS_DELETE_OWNED"),
        "거절 갈래 제거": ("if (verdict == PCV_OVS_DELETE_REFUSED) {", "if (0) {"),
        "overlay 거절 갈래 제거": ("if (verdict == PCV_OVS_DELETE_OVERLAY) {", "if (0) {"),
        "부재 재확인 제거": ("if (verdict == PCV_OVS_DELETE_ABSENT) {", "if (0) {"),
        "fake 브리지 거절 제거": ("if (g_strv_contains((const gchar *const *)names, br)) {", "if (0) {"),
        "조회 시간 제한 제거": ('find_argv[] = {"ovs-vsctl", "--timeout=5", ', 'find_argv[] = {"ovs-vsctl", '),
        "목록 시간 제한 제거": ('list_argv[] = {"ovs-vsctl", "--timeout=5", ', 'list_argv[] = {"ovs-vsctl", '),
        "포트 시간 제한 제거": ('ports_argv[] = {"ovs-vsctl", "--timeout=5", ', 'ports_argv[] = {"ovs-vsctl", '),
        "이름 검증 제거": ("!pcv_validate_bridge_name(br) || br[0] == '-'", "br[0] == '-'"),
        "앞 '-' 거부 제거": ("!pcv_validate_bridge_name(br) || br[0] == '-'", "!pcv_validate_bridge_name(br)"),
        "삭제 실패를 성공으로": ("if (!pcv_spawn_sync(delete_argv, NULL, NULL, &error)) {",
                        "if (!pcv_spawn_sync(delete_argv, NULL, NULL, &error) && 0) { } if (0) {"),
        "읽기 실패 갈래 제거": ("if (verdict == PCV_OVS_DELETE_UNREADABLE) {", "if (0) {"),
        "부재도 삭제": ("if (verdict == PCV_OVS_DELETE_OWNED) {", "if (verdict != PCV_OVS_DELETE_REFUSED) {"),
        "조건 없는 삭제": ('"--", "wait-until", "Bridge", br, owner_condition,', '"--if-exists",'),
        "시간 제한 제거": ('"ovs-vsctl", "--timeout=5", "--", "wait-until"', '"ovs-vsctl", "--", "wait-until"'),
        "포트 검사 제거": ("if (!ports || *g_strstrip(ports)) {", "if (0) {"),
        "포트 조회 실패 무시": ("if (!pcv_spawn_sync(ports_argv, &ports, NULL, &error)) {",
                          "if (!pcv_spawn_sync(ports_argv, &ports, NULL, &error) && 0) { } if (0) {"),
    }
    for label, (old, new) in mutants.items():
        assert text.count(old) == 1, f"앵커 변경: {label}"
        if not violations(text.replace(old, new)):
            print(f"FAIL: 반사실을 놓쳤다: {label}", file=sys.stderr)
            return 1
    print("[PASS] network.ovs.delete 소유 판정 배선")
    return 0


if __name__ == "__main__":
    sys.exit(main())
