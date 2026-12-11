#!/usr/bin/env python3
                          
                                                                              
                                                                  
                                                                                            
                                                                       
                                   
 
                      
                                                                           
                                                                     
                                                                              
                                                         
                                    
from __future__ import annotations

import argparse
import os
import re
import sys
import tempfile
from pathlib import Path

ROOT = Path(os.environ.get("PCV_RATCHET_ROOT") or Path(__file__).resolve().parents[1])
BASELINE_REL = "scripts/rpc_string_getter_baseline.txt"
                                                                             
REQUEST_GLOBS = ("src/modules/dispatcher/*.c", "src/api/*.c")
REQUEST_FILES = ("src/modules/network/network_manager.c",                                 
                 "src/modules/network/network_ovs_delete.c",
                 "src/modules/network/security_group.c")                                                
                                                                      
RECEIVERS = frozenset({"params", "p", "body"})
                                                 
FILE_RECEIVERS = {
    "src/api/dispatcher.c": frozenset({"obj"}),
    "src/api/uds_server.c": frozenset({"obj"}),
    "src/api/ws_server.c": frozenset({"obj"}),
    "src/modules/network/security_group.c": frozenset({"rule"}),
}
CALL_RE = re.compile(r"\bjson_object_get_string_member(?:_with_default)?\s*\(\s*([A-Za-z_]\w*)\s*,")


def strip_comments(text: str) -> str:
                                                                  
    text = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group().count("\n"), text, flags=re.DOTALL)
    return re.sub(r"//[^\n]*", "", text)


def count_calls(text: str, receivers: frozenset) -> int:
                                                                
    return sum(1 for m in CALL_RE.finditer(strip_comments(text)) if m.group(1) in receivers)


def request_files(root: Path) -> list[str]:
                                                                      
    rels = {p.relative_to(root).as_posix() for g in REQUEST_GLOBS for p in root.glob(g) if p.is_file()}
    rels.update(REQUEST_FILES)
    return sorted(rels)


def receivers_for(rel: str) -> frozenset:
    return RECEIVERS | FILE_RECEIVERS.get(rel, frozenset())


def load_baseline(root: Path) -> dict[str, int]:
    base = {}
    p = root / BASELINE_REL
    if p.exists():
        for line in p.read_text().splitlines():
            if line.strip() and not line.startswith("#"):
                n, rel = line.split("\t")
                base[rel] = int(n)
    return base


def write_baseline(root: Path, base: dict[str, int]) -> None:
    head = ("# 요청 매개변수 문자열 raw getter 래칫 기준선 () — 파일별 호출 수.\n"
            "# 줄이는 방향만 허용한다. 갱신은 scripts/check_rpc_string_getter.py --tighten (값을 올리지 않는다).\n"
            "# 새 코드는 pcv_rpc_params_get_string/_opt_string(src/modules/dispatcher/rpc_utils.h)을 쓴다.\n")
    body = "".join(f"{n}\t{rel}\n" for rel, n in sorted(base.items(), key=lambda kv: (-kv[1], kv[0])) if n > 0)
    (root / BASELINE_REL).write_text(head + body)


def counts(root: Path) -> dict[str, int]:
    out = {}
    for rel in request_files(root):
        p = root / rel
        out[rel] = count_calls(p.read_text(errors="replace"), receivers_for(rel)) if p.exists() else -1
    return out


def check(root: Path) -> tuple[list[str], list[str], dict[str, int]]:
    base = load_baseline(root)
    now = counts(root)
    fails, warns = [], []
    for rel, n in now.items():
        if n < 0:
            fails.append(f"{rel}: 요청 처리 파일 목록에 있으나 없다 — REQUEST_FILES를 고친다")
            continue
        limit = base.get(rel, 0)
        if n > limit:
            fails.append(f"{rel}: raw 문자열 getter {n}곳 > 기준선 {limit}곳 — "
                         "pcv_rpc_params_get_string/_opt_string(rpc_utils.h)을 쓴다")
        elif n < limit:
            warns.append(f"{rel}: {n}곳 < 기준선 {limit}곳 — --tighten으로 기준선을 낮춘다")
    for rel in sorted(set(base) - set(now)):
        fails.append(f"{rel}: 기준선에 있으나 요청 처리 파일이 아니다 — 기준선에서 지운다")
    return fails, warns, now


def tighten(root: Path) -> int:
    base = load_baseline(root)
    now = counts(root)
    new = {rel: min(n, now[rel]) for rel, n in base.items() if now.get(rel, -1) > 0}
    write_baseline(root, new)
    print(f"[rpc-string-getter] 기준선 합계 {sum(base.values())} → {sum(new.values())}곳")
    return 0


def self_test() -> int:
    cases = []
    raw = 'const gchar *a = json_object_get_string_member(params, "a");'
    cases.append(("raw getter를 센다", count_calls(raw, RECEIVERS) == 1))
    multi = 'x = json_object_get_string_member_with_default(\n    params,\n    "k", "");'
    cases.append(("여러 줄 _with_default를 센다", count_calls(multi, RECEIVERS) == 1))
    cases.append(("주석 안 호출은 세지 않는다",
                  count_calls('/* json_object_get_string_member(params, "a") */\n// json_object_get_string_member(p, "b")',
                              RECEIVERS) == 0))
    cases.append(("도우미는 세지 않는다",
                  count_calls('pcv_rpc_params_get_string(params, "a"); pcv_rpc_params_get_opt_string(params, "b", NULL, &b);',
                              RECEIVERS) == 0))
    cases.append(("요청 객체가 아닌 수신자는 세지 않는다",
                  count_calls('json_object_get_string_member(cfg, "url");', RECEIVERS) == 0))
    cases.append(("파일별 추가 수신자", count_calls('json_object_get_string_member(obj, "method")',
                                                   receivers_for("src/api/dispatcher.c")) == 1
                  and count_calls('json_object_get_string_member(obj, "x")', receivers_for("src/api/rest_x.c")) == 0))
    with tempfile.TemporaryDirectory() as d:
        r = Path(d)
        for rel in ("src/modules/dispatcher", "src/api", "src/modules/network", "scripts"):
            (r / rel).mkdir(parents=True)
        for rel in REQUEST_FILES:
            (r / rel).write_text("/* empty */\n")
        h = r / "src/modules/dispatcher/handler_x.c"
        h.write_text(raw + "\n" + raw.replace('"a"', '"b"') + "\n")
        write_baseline(r, {"src/modules/dispatcher/handler_x.c": 2})
        cases.append(("기준선 그대로 PASS", check(r)[0] == []))
        h.write_text(h.read_text() + raw.replace('"a"', '"c"') + "\n")
        cases.append(("raw 호출 하나 더하면 FAIL", any("handler_x.c" in f for f in check(r)[0])))
        h.write_text(raw + "\n")
        cases.append(("줄면 WARN만", check(r)[0] == [] and check(r)[1] != []))
        tighten(r)
        cases.append(("--tighten은 낮추기만", load_baseline(r) == {"src/modules/dispatcher/handler_x.c": 1}))
        (r / "src/api/rest_new.c").write_text('json_object_get_string_member(body, "k");\n')
        cases.append(("기준선 없는 새 파일의 raw 호출 FAIL", any("rest_new.c" in f for f in check(r)[0])))
        (r / "src/api/rest_new.c").unlink()
        write_baseline(r, {"src/modules/dispatcher/handler_x.c": 1, "src/modules/dispatcher/gone.c": 3})
        cases.append(("사라진 기준선 경로 FAIL", any("gone.c" in f for f in check(r)[0])))
    ok = True
    for name, passed in cases:
        if not passed:
            ok = False
            print(f"[SELF-TEST FAIL] {name}")
    print("[rpc-string-getter] self-test " + ("PASS" if ok else "FAIL") + f" ({len(cases)} cases)")
    return 0 if ok else 1


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--tighten", action="store_true", help="기준선을 현재 호출 수로 낮춘다(올리지 않는다)")
    ap.add_argument("--self-test", action="store_true")
    ap.add_argument("--init", action="store_true", help="기준선이 없을 때 한 번만: 현재 호출 수로 고정")
    a = ap.parse_args(argv)
    if a.self_test:
        return self_test()
    if a.init:
        if (ROOT / BASELINE_REL).exists():
            print("기준선이 이미 있다 — --init은 처음 한 번만 쓴다", file=sys.stderr)
            return 2
        write_baseline(ROOT, {rel: n for rel, n in counts(ROOT).items() if n > 0})
        print(f"[rpc-string-getter] 기준선 생성: 합계 {sum(load_baseline(ROOT).values())}곳")
        return 0
    if a.tighten:
        return tighten(ROOT)
    fails, warns, now = check(ROOT)
    for w in warns:
        print("WARN " + w)
    total = sum(n for n in now.values() if n > 0)
    if fails:
        print(f"[rpc-string-getter] FAIL: {len(fails)}건")
        for f in fails:
            print(" - " + f)
        return 1
    print(f"[rpc-string-getter] PASS: 요청 처리 파일 {len(now)}개, raw 문자열 getter {total}곳 "
          f"/ 기준선 {sum(load_baseline(ROOT).values())}곳")
    return 0


if __name__ == "__main__":
    sys.exit(main())
