#!/usr/bin/env python3
                                                                                                                 
                                                                                            
                          
                                                       
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
SOURCE = ROOT / "src/modules/dispatcher/handler_container.c"


def body(text: str, name: str) -> str:
    m = re.search(r"^%s\(" % re.escape(name), text, re.M)
    assert m, name
    start = text.index("{", m.start())
    depth = 0
    for i in range(start, len(text)):
        depth += {"{": 1, "}": -1}.get(text[i], 0)
        if depth == 0:
            return text[start:i]
    raise AssertionError(name)


def violations(text: str) -> list[str]:
    out = []
    for name in ("handle_container_env_set", "handle_container_env_delete"):
        b = body(text, name)
        if "g_file_set_contents(" in b:
            out.append(f"{name}: config 를 g_file_set_contents 로 쓰면 링크를 따라가 읽고 링크 자리를 바꾼다")
        call = "pcv_lxc_userns_config_rewrite(PCV_LXC_PATH, name, pcv_lxc_env_rewrite,"
        if call not in b:
            out.append(f"{name}: 쓰기는 pcv_lxc_userns_config_rewrite 를 지나야 한다")
            continue
        tail = b[b.index(call):]
        if "if (!saved)" not in tail or "PURE_RPC_ERR_INTERNAL_ERROR" not in tail[tail.index("if (!saved)"):]:
            out.append(f"{name}: 쓰기 실패는 -32603 으로 답해야 한다")
        if tail.find("if (!saved)") > tail.find("pure_rpc_build_success_response("):
            out.append(f"{name}: 실패 확인이 성공 응답보다 앞서야 한다")
    return out


def main() -> int:
    text = SOURCE.read_text(encoding="utf-8")
    found = violations(text)
    if found:
        for item in found:
            print(f"FAIL: {item}", file=sys.stderr)
        return 1
    mutants = {
        "set 을 옛 쓰기로": ("gboolean saved = pcv_lxc_userns_config_rewrite(PCV_LXC_PATH, name, pcv_lxc_env_rewrite, &env_edit, &write_err);\n    g_clear_pointer(&cfg_lock, g_mutex_locker_free);\n    g_free(config_path);",
                            "gboolean saved = g_file_set_contents(config_path, \"x\", -1, NULL);\n    g_clear_pointer(&cfg_lock, g_mutex_locker_free);\n    g_free(config_path);"),
        "delete 실패 무시": ("    if (!saved) {\n        g_autofree gchar *m = g_strdup_printf(\"Failed to persist container environment: %s\", write_err ? write_err->message : \"unknown\");\n        gchar *e = pure_rpc_build_error_response(rpc_id, PURE_RPC_ERR_INTERNAL_ERROR, m);\n        g_clear_error(&write_err);\n        pure_uds_server_send_response(server, conn, e); g_free(e); return;\n    }\n\n    JsonObject *res_env",
                              "\n    JsonObject *res_env"),
    }
    for label, (old, new) in mutants.items():
        assert text.count(old) == 1, f"앵커 변경: {label} ({text.count(old)})"
        if not violations(text.replace(old, new)):
            print(f"FAIL: 반사실을 놓쳤다: {label}", file=sys.stderr)
            return 1
    print("[PASS] container env 쓰기 배선")
    return 0


if __name__ == "__main__":
    sys.exit(main())
