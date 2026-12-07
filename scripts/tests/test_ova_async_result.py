#!/usr/bin/env python3
                          
                                                                                 
                         
                                                                    
                                                                        
                                                         
 
                      
                                                       
                                               
                                                             

             
                        
                           
                                  
                                 
                                
   
import os
import subprocess
import sys
import tempfile
from pathlib import Path

GATE = Path(__file__).resolve().parent.parent / "check_ova_async_result.py"
DISPATCHER = Path(__file__).resolve().parent.parent.parent / "src" / "modules" / "dispatcher" / "handler_vm_ova.c"

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import rpc_extract              

REPO_ROOT = Path(__file__).resolve().parent.parent.parent
                                                      
_POOL_FN = rpc_extract.current_fn_name(REPO_ROOT, "_valid_vm_storage_pool")
POOL_CHECK = f"    if (pool && pool[0] && !{_POOL_FN}(pool)) {{"
LOCK_CALL = "        op_lock = pcv_vm_lock_acquire(name, VM_OP_CREATING, &import_lock_err);"
PREFLIGHT = "        virDomainPtr existing = virDomainLookupByName(conn, name);\n"
DISK_EXISTS_UNLOCK = (
    "        if (disk_exists) {\n"
    "            pcv_vm_lock_release(op_lock);\n"
)
CTX_FREE_UNLOCK = "    g_clear_pointer(&ctx->lock, pcv_vm_lock_release);\n"


def _source() -> str:
    return DISPATCHER.read_text(encoding="utf-8")


def _run_gate_on(text: str) -> int:
    handle = tempfile.NamedTemporaryFile("w", suffix="_dispatcher.c", delete=False)
    handle.write(text)
    handle.close()
    try:
        return subprocess.run([sys.executable, str(GATE), handle.name],
                              capture_output=True, text=True).returncode
    finally:
        os.unlink(handle.name)


def _mutate(old: str, new: str) -> str:
    text = _source()
    assert text.count(old) == 1, f"앵커 포맷 변경? {old!r}"
    return text.replace(old, new)


def test_gate_passes_on_current_tree():
                       
    result = subprocess.run([sys.executable, str(GATE)], capture_output=True, text=True)
    assert result.returncode == 0, f"{result.stdout}\n{result.stderr}"


def test_missing_pool_validation_fails():
                                  
    assert _run_gate_on(_mutate(POOL_CHECK, "    if (0) {")) == 1


def test_missing_name_lock_fails():
                                   
    assert _run_gate_on(_mutate(LOCK_CALL, "        op_lock = NULL;")) == 1


def test_lock_after_preflight_fails():
                                              
    text = _source()
    assert text.count(PREFLIGHT) == 1 and text.count(LOCK_CALL) == 1
    mutated = text.replace(PREFLIGHT, "        virDomainPtr existing = NULL;\n")
    mutated = mutated.replace(
        LOCK_CALL,
        "        virConnectPtr pre = NULL; (void)virDomainLookupByName(pre, name);\n" + LOCK_CALL)
    assert _run_gate_on(mutated) == 1


def test_missing_unlock_on_rejection_fails():
                                                    
    assert _run_gate_on(_mutate(DISK_EXISTS_UNLOCK, "        if (disk_exists) {\n")) == 1


def test_ctx_free_without_unlock_fails():
                                      
    assert _run_gate_on(_mutate(CTX_FREE_UNLOCK, "")) == 1


OWNER_CAPTURE = '    ctx->owner = g_strdup(pcv_disp_json_string_member(params, "_pcv_caller_sub"));\n'
OWNER_APPLY = "pcv_vm_xml_with_owner_metadata(domain_xml, ctx->owner)"
OWNER_CHECK_FAIL = '                audit_error = "owner metadata failed";\n                g_free(domain_xml);\n                goto import_define_fail;\n'

def test_missing_owner_capture_fails():

    assert _run_gate_on(_mutate(OWNER_CAPTURE, "")) == 1

def test_define_without_owner_fails():

    assert _run_gate_on(_mutate(OWNER_APPLY, "g_strdup(domain_xml)")) == 1

def test_owner_failure_that_defines_anyway_fails():

    assert _run_gate_on(_mutate(OWNER_CHECK_FAIL, OWNER_CHECK_FAIL.replace("                goto import_define_fail;\n", ""))) == 1

if __name__ == "__main__":
    tests = [v for k, v in sorted(globals().items()) if k.startswith("test_") and callable(v)]
    failed = 0
    for t in tests:
        try:
            t()
            print(f"OK   {t.__name__}")
        except AssertionError as e:
            failed += 1
            print(f"FAIL {t.__name__}: {e}")
    print(f"[test_ova_async_result] {len(tests) - failed}/{len(tests)} passed")
    sys.exit(1 if failed else 0)
