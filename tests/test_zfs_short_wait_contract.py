#!/usr/bin/env python3
                                                                                                   
                                                                                                
                                                                                
                                                              
                                                           
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

                                          
SYNC_WORKERS = [
    ("src/modules/dispatcher/handler_storage.c", "_zvol_op_worker(GTask"),
    ("src/modules/dispatcher/handler_snapshot.c", "_snap_sync_worker(GTask"),
    ("src/modules/dispatcher/handler_snapshot.c", "_delete_all_worker(GTask"),
    ("src/modules/lxc/lxc_driver.c", "_snap_delete_thread(GTask"),
    ("src/modules/lxc/lxc_driver.c", "_snap_create_thread(GTask"),

]
                                                              
POWERED_OFF_ROLLBACKS = [
    ("src/modules/dispatcher/handler_snapshot.c", "_rollback_worker(GTask"),
    ("src/modules/lxc/lxc_rollback.c", "_rb_zfs_rollback(const"),
]
CALL = re.compile(r"\bpcv_zfs_(?:create|destroy|snapshot|rollback|clone)_locked(_short)?\s*\(")


def body(text, signature):
                                      
    start = text.index(signature)
    open_at = text.index("{", start)
    depth = 0
    for i in range(open_at, len(text)):
        depth += {"{": 1, "}": -1}.get(text[i], 0)
        if depth == 0:
            return text[open_at:i]
    raise AssertionError(signature)


def sync_violations(sources):
    bad = []
    for rel, signature in SYNC_WORKERS:
        calls = CALL.findall(body(sources[rel], signature))
        if not calls or any(not short for short in calls):
            bad.append(signature)
    return bad


def load():
    return {rel: (ROOT / rel).read_text(encoding="utf-8") for rel, _ in SYNC_WORKERS}


def test_sync_rpc_workers_use_short_wait():
    assert sync_violations(load()) == []


def test_contract_catches_long_wait_in_each_worker():
    for rel, signature in SYNC_WORKERS:
        sources = load()
        text = sources[rel]
        at = text.index(signature)
        short_at = text.index("_locked_short", at) + len("_locked")
        sources[rel] = text[:short_at] + text[short_at + len("_short"):]
        assert signature in sync_violations(sources), signature


def test_rollback_after_power_off_waits_long():
    for rel, signature in POWERED_OFF_ROLLBACKS:
        text = (ROOT / rel).read_text(encoding="utf-8")
        calls = CALL.findall(body(text, signature))
        assert calls and all(not short for short in calls), signature


def test_lxc_snapshot_create_keeps_the_error_code_for_busy_mapping():
                                                                                            
    text = (ROOT / "src/modules/lxc/lxc_driver.c").read_text(encoding="utf-8")
    assert "error ? error->code : G_IO_ERROR_FAILED" in body(text, "_snap_create_thread(GTask")
    handler = (ROOT / "src/modules/dispatcher/handler_container.c").read_text(encoding="utf-8")
    assert "G_IO_ERROR_TIMED_OUT) ? PURE_RPC_ERR_BUSY" in body(handler, "_on_snap_create_done(GObject")


def test_only_sync_workers_use_short_wait():
                                                                  
    allowed = {rel for rel, _ in SYNC_WORKERS} | {"src/utils/pcv_zfs_exec.c", "src/utils/pcv_zfs_exec.h"}
    users = {str(p.relative_to(ROOT)) for p in (ROOT / "src").rglob("*.[ch]")
             if "_locked_short" in p.read_text(encoding="utf-8", errors="replace")}
    assert users <= allowed, users - allowed
