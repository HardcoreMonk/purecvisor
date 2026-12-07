#!/usr/bin/env python3




                          
                                                           
                                                                                      
                                                                                                                            
 
                      
                                                                                                                    
                                                                      
                                                                                
                                                                
                                                                              
                                                                 
   
                                            

                                                                              
                                                                               
                                        
   

from __future__ import annotations

import re
import sys
from pathlib import Path


sys.path.insert(0, str(Path(__file__).resolve().parent))
import rpc_extract

REPO_ROOT = Path(__file__).resolve().parent.parent


def _read(path: Path) -> str:
    try:
        return path.read_text(encoding="utf-8")
    except OSError as exc:
        print(f"ERROR: failed to read {path}: {exc}", file=sys.stderr)
        sys.exit(2)


def _function_body(text: str, name: str) -> str:
    pattern = re.compile(
        rf"(?:static\s+)?\w+\s+{re.escape(name)}\s*\([^)]*\)\s*\{{"
    )
    match = pattern.search(text)
    if not match:
        print(f"FAIL: missing {name}()", file=sys.stderr)
        sys.exit(1)

    depth = 0
    start = match.end() - 1
    for pos in range(start, len(text)):
        char = text[pos]
        if char == "{":
            depth += 1
        elif char == "}":
            depth -= 1
            if depth == 0:
                return text[start + 1:pos]

    print(f"ERROR: could not parse {name}()", file=sys.stderr)
    sys.exit(2)


def _fail(message: str) -> int:
    print(f"FAIL: {message}", file=sys.stderr)
    return 1


def _strip_comments(code: str) -> str:


    out = []
    i, n = 0, len(code)
    state, quote = "code", ""
    while i < n:
        ch, nxt = code[i], code[i + 1] if i + 1 < n else ""
        if state == "code":
            if ch == "/" and nxt == "/":
                state = "line"; out.append("  "); i += 2; continue
            if ch == "/" and nxt == "*":
                state = "block"; out.append("  "); i += 2; continue
            if ch in ('"', "'"):
                state, quote = "literal", ch
            out.append(ch); i += 1
        elif state == "literal":
            out.append(ch)
            if ch == "\\" and i + 1 < n:
                out.append(code[i + 1]); i += 2; continue
            if ch == quote or ch == "\n":
                state = "code"
            i += 1
        elif state == "line":
            if ch == "\n":
                state = "code"; out.append("\n")
            else:
                out.append(" ")
            i += 1
        else:
            if ch == "*" and nxt == "/":
                state = "code"; out.append("  "); i += 2; continue
            out.append("\n" if ch == "\n" else " "); i += 1
    return "".join(out)


def check_import_name_lock(import_handler: str, ctx_free: str, import_ctx: str) -> list[str]:







    handler = _strip_comments(import_handler)
    fails = []
    pool_fn = rpc_extract.current_fn_name(REPO_ROOT, "_valid_vm_storage_pool")
    if f"{pool_fn}(pool)" not in handler:
        fails.append("OVA import validates pool with the vm.create dataset validator")
    lock_at = handler.find("pcv_vm_lock_acquire(name, VM_OP_CREATING")
    preflight_at = handler.find("virDomainLookupByName(conn, name)")
    if lock_at < 0 or preflight_at < 0 or lock_at > preflight_at:
        fails.append("OVA import takes the target-name op-lock before preflight checks")
    else:
        after_lock = handler[lock_at:]

        returns = after_lock.count("return;") - 1
        unlocks = after_lock.count("pcv_vm_lock_release(op_lock)")
        if returns != unlocks:
            fails.append(f"OVA import releases the op-lock on every rejection after locking "
                         f"({unlocks} unlocks for {returns} returns)")
    if "ctx->lock = op_lock;" not in handler:
        fails.append("OVA import hands the op-lock to the worker context")
    if "PcvVmLock *lock;" not in _strip_comments(import_ctx):
        fails.append("OvaImportCtx carries the PcvVmLock handle")
    if "g_clear_pointer(&ctx->lock, pcv_vm_lock_release);" not in _strip_comments(ctx_free):
        fails.append("OVA import context free releases the op-lock")
    return fails


def check_import_owner(import_handler: str, worker: str, ctx_free: str) -> list[str]:

    handler = _strip_comments(import_handler)
    body = _strip_comments(worker)
    fails = []
    if 'ctx->owner = g_strdup(pcv_disp_json_string_member(params, "_pcv_caller_sub"));' not in handler:
        fails.append("OVA import captures the vm.create owner value (_pcv_caller_sub)")
    apply_at = body.find("pcv_vm_xml_with_owner_metadata(domain_xml, ctx->owner)")
    check_at = body.find('strstr(domain_xml, "<pcv:owner")')
    define_at = body.find("virDomainDefineXML(conn, domain_xml)")
    if not (0 <= apply_at < check_at < define_at):
        fails.append("OVA import adds the owner metadata and verifies it before define")
    elif "goto import_define_fail;" not in body[check_at:define_at]:
        fails.append("OVA import fails instead of defining without the owner")
    if "g_free(ctx->owner);" not in _strip_comments(ctx_free):
        fails.append("OVA import context free releases the owner")
    return fails

def main(argv: list[str] | None = None) -> int:
    argv = sys.argv if argv is None else argv
    text = (_read(Path(argv[1])) if len(argv) > 1
            else rpc_extract.dispatcher_family_text(REPO_ROOT))
    section_match = re.search(
        r"typedef struct \{(?P<ctx>.*?)\} OvaExportCtx;(?P<section>.*?)"
        r"(?=typedef struct\s*\{\s*gchar\s*\*ova_path;)",
        text,
        re.DOTALL,
    )
    if not section_match:
        return _fail("could not find the OVA export section")

    ctx_body = section_match.group("ctx")
    section = section_match.group("section")
    worker = _function_body(text, "_ova_export_worker")
    import_worker = _function_body(text, "_ova_import_worker")
    import_handler = _function_body(text, rpc_extract.current_fn_name(REPO_ROOT, "_handle_vm_import_ova"))

    required_tokens = {
        "OvaExportCtx carries job_id": "gchar *job_id;" in ctx_body,
        "accepted response exposes job_id": 'json_object_set_string_member(obj, "job_id", job_id)' in section,
        "worker context copies job_id": "ctx->job_id = g_strdup(job_id);" in section,
        "worker carries captured generation": "PcvJobRef *job_ref;" in ctx_body and "ctx->job_ref = job_ref;" in section,

        "worker journals and broadcasts completion": "pcv_ws_finish_job(ctx->job_ref" in section,
        "worker records actual result once": worker.count("_ova_export_record_result(ctx, audit_ok") == 1,
        "worker return follows actual result": "g_task_return_boolean(task, audit_ok)" in worker,
        "qemu-img failure reaches cleanup": "qemu-img convert failed" in worker and "goto ova_cleanup;" in worker,
        "tar failure reaches cleanup": "tar failed" in worker and "goto ova_cleanup;" in worker,
    }
    for description, ok in required_tokens.items():
        if not ok:
            return _fail(description)

    forbidden_tokens = [
        "cleanup 경유 시도 모두 ok",
        "기존 동작 유지",
    ]
    for token in forbidden_tokens:
        if token in section:
            return _fail(f"false-success compatibility comment remains: {token}")

    import_required_tokens = {
        "OVA import has zvol cleanup helper": "_ova_import_destroy_zvol" in text,
        "OVA import fails on zfs create failure": 'terminal_result = g_strdup("\\"zfs create failed\\"")' in import_worker,
        "OVA import completes once with captured generation": import_worker.count("pcv_ws_finish_job(ctx->job_ref") == 1,
        "OVA import destroys created zvol on worker failure": "_ova_import_destroy_zvol(created_zvol_dataset)" in import_worker,
        "OVA import probes ZFS pool with zfs list": "use_zvol = pcv_spawn_sync(pool_argv" in import_worker,
        "OVA import waits for the udev zvol device": "zvol device did not appear" in import_worker,
        "OVA import reuses the pre-created zvol target": '"qemu-img", "convert", "-n", "-f", "vmdk"' in import_worker,
        "OVA import generates XML without auto-start": '"--print-xml"' in import_worker,
        "OVA import normalizes block/file disk source": "pcv_ova_import_normalize_domain_xml" in import_worker,
        "OVA import defines normalized XML": "virDomainDefineXML(conn, domain_xml)" in import_worker,
        "OVA import preflights target domain": "virDomainLookupByName(conn, name)" in import_handler,
        "OVA import preflights raw .raw collision": '"%s/%s.raw"' in import_handler,
        "OVA import rejects disk collision before accepted": "Target VM disk already exists" in import_handler,
    }
    for description, ok in import_required_tokens.items():
        if not ok:
            return _fail(description)

    import_ctx_match = re.search(r"typedef struct \{(?P<ctx>[^{}]*)\} OvaImportCtx;", text)
    if not import_ctx_match:
        return _fail("could not find OvaImportCtx")
    lock_fails = check_import_name_lock(import_handler,
                                        _function_body(text, "_free_ova_import_ctx"),
                                        import_ctx_match.group("ctx"))
    if lock_fails:
        return _fail(lock_fails[0])
    owner_fails = check_import_owner(import_handler, import_worker,
                                     _function_body(text, "_free_ova_import_ctx"))
    if owner_fails:
        return _fail(owner_fails[0])

    print("[PASS] OVA import/export async result guard structure is present")
    return 0


if __name__ == "__main__":
    sys.exit(main())
