#!/usr/bin/env python3
                                                                           
                                                                                   
                                                                               
                                                                  
import re
import shlex
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def code(rel: str) -> str:
                                         
    return re.sub(r"/\*.*?\*/|//[^\n]*", lambda m: re.sub(r"[^\n]", " ", m[0]),
                  (ROOT / rel).read_text(), flags=re.S)


def body(text: str, signature: str) -> str:
    start = text.index(signature)
    i = text.index("{", start)
    depth = 0
    for j in range(i, len(text)):
        depth += (text[j] == "{") - (text[j] == "}")
        if depth == 0:
            return text[i:j + 1]
    raise AssertionError(signature)


class TaskActor(unittest.TestCase):
    def test_new_task_captures_scope_actor(self):
        b = body(code("src/api/drain.c"), "pcv_drain_task_new(gpointer source")
        self.assertIn("pcv_rpc_completion_actor()", b)
        self.assertIn("pcv_drain_task_set_actor(task, actor)", b)

    def test_task_actor_rejects_non_task_pointer(self):
                                                                                                     
        cc = shutil.which("gcc-14") or shutil.which("cc")
        flags = shlex.split(subprocess.check_output(["pkg-config", "--cflags", "gio-2.0", "json-glib-1.0"], text=True))
        with tempfile.TemporaryDirectory() as d:
            good, bad = Path(d) / "good.c", Path(d) / "bad.c"
            good.write_text('#include "api/drain.h"\n'
                            'const gchar *probe(GAsyncResult *res, GTask *task)'
                            ' { return pcv_drain_task_actor(res) ? pcv_drain_task_actor(res) : pcv_drain_task_actor(task); }\n')
            bad.write_text('#include <json-glib/json-glib.h>\n#include "api/drain.h"\n'
                           'const gchar *probe(JsonObject *res) { return pcv_drain_task_actor(res); }\n')
            run = lambda f: subprocess.run([cc, "-std=gnu23", "-fsyntax-only", "-Werror", f"-I{ROOT / 'src'}", *flags, str(f)],
                                           capture_output=True, text=True)
            ok = run(good)
            self.assertEqual(ok.returncode, 0, ok.stderr)
            r = run(bad)
            self.assertNotEqual(r.returncode, 0)
            self.assertIn("_Generic", r.stderr)


class DispatcherActor(unittest.TestCase):
    def test_scope_actor_set_right_after_begin_with_local_fallback(self):
        d = code("src/api/dispatcher.c")
        begin = d.index("pcv_rpc_completion_begin(method);")
        self.assertRegex(d[begin:begin + 120], r"pcv_rpc_completion_begin\(method\);\s*pcv_rpc_completion_set_actor\(audit_username\);")
        self.assertIn("? _audit_sub : PCV_AUDIT_ACTOR_LOCAL)", d)
        self.assertNotIn('caller_sub ? caller_sub : "-"', d)                              
        self.assertIn("pcv_rpc_completion_should_audit(completion, is_async)", d)
        self.assertNotIn("if (!is_async && !completion.direct_audit)", d)

    def test_existing_fallbacks_use_scope_actor(self):
        self.assertIn("pcv_rpc_completion_actor()", body(code("src/modules/dispatcher/handler_vpc.c"), "_caller_scope("))
        self.assertNotIn('"uds-local"', code("src/modules/dispatcher/handler_vm_inspect.c"))
        self.assertIn("data->actor = g_strdup(pcv_rpc_completion_actor());", code("src/modules/dispatcher/handler_accel.c"))


class OffloadLane(unittest.TestCase):
                                                                        

    def test_lane_scope_actor_set_right_after_begin(self):
        b = body(code("src/modules/dispatcher/rpc_offload.c"), "_lane_worker(gpointer data")
        self.assertRegex(b, r"pcv_rpc_completion_begin\(r->method\);\s*pcv_rpc_completion_set_actor\(r->actor\);")

    def test_lane_and_main_share_rpc_finish(self):
        d = code("src/api/dispatcher.c")
        self.assertIn("pcv_prom_rpc_end", body(d, "_rpc_finish(const gchar *method"))
        self.assertIn("pcv_rpc_completion_should_audit(completion, is_async)", body(d, "_rpc_finish(const gchar *method"))
        self.assertEqual(d.count("pcv_prom_rpc_end("), 1)                    
        self.assertEqual(d.count("pcv_prom_rpc_start("), 1)
        self.assertIn(".finish = _rpc_finish", d)
        self.assertIn(".owner_check = _dispatch_owner_check", d)
        disp = body(d, "void purecvisor_dispatcher_dispatch(")
        self.assertIn("_rpc_finish(method, rpc_id_str, audit_username, audit_target, _rpc_start_us, pcv_rpc_completion_finish());", disp)
                                                               
        self.assertLess(disp.index("pcv_rpc_offload_submit(&oreq)"), disp.index("_dispatch_owner_check(method, params,"))
        self.assertLess(disp.index("_dispatch_role_check(method, params,"), disp.index("pcv_rpc_offload_submit(&oreq)"))

    def test_owner_check_is_not_in_role_check(self):
        d = code("src/api/dispatcher.c")
        role = body(d, "_dispatch_role_check(const gchar *method")
        self.assertNotIn("owner_scoped_method_allowed", role)
        self.assertIn("pcv_dispatcher_vm_target_aliases_valid", role)
        owner = body(d, "_dispatch_owner_check(const gchar *method")
        self.assertIn("pcv_disp_vm_owner_scoped_method_allowed", owner)
        self.assertIn("pcv_disp_container_owner_scoped_method_allowed", owner)

    def test_send_response_first_line_captures(self):
        for rel in ("src/api/uds_server.c", "tests/test_stubs.c"):
            b = body(code(rel), "void pure_uds_server_send_response(")
            self.assertLess(b.index("pcv_rpc_offload_capture(response)"), b.index("response") + 40, rel)


class LateResponseAudit(unittest.TestCase):
    def test_container_exec_audits_name_only(self):
                                                                     
        b = body(code("src/modules/dispatcher/handler_container.c"), "_on_exec_done(GObject *src")
        line = next(l for l in b.splitlines() if "pcv_audit_log(" in l)
        self.assertIn('"container.exec", ctx->name,', line)
        self.assertNotIn("cmd", line)
        self.assertNotIn("str_param", line)

    def test_hotplug_callback_audits_method_field(self):
        b = body(code("src/modules/dispatcher/handler_vm_hotplug.c"), "static void hotplug_callback(GObject")
        self.assertIn("pcv_audit_log(pcv_drain_task_actor(res), ctx->method, ctx->vm_id", b)


class DerivedSubmission(unittest.TestCase):
    def test_batch_handlers_carry_queue_actor(self):
        a = code("src/modules/dispatcher/handler_vm_admin.c")
        self.assertIn('.origin = "vm.batch", .actor = actor }', body(a, "static gboolean _vm_batch_start_submit("))
        self.assertIn('pcv_vm_start_report_rejected(vm, "vm.batch", reason, actor)', body(a, "static void _vm_batch_start_report("))
        self.assertIn('vm, "vm.batch", actor,', body(a, "static gboolean _vm_batch_stop_submit("))
        self.assertIn('pcv_vm_stop_report_rejected(vm, "vm.batch", reason, actor)', body(a, "static void _vm_batch_stop_report("))
        self.assertEqual(a.count("pcv_rpc_completion_actor() }"), 2)                      

    def test_start_request_actor_overrides_task(self):
        self.assertIn("pcv_drain_task_set_actor(task, req->actor)", code("src/modules/dispatcher/handler_vm_start.c"))
        self.assertIn(".actor = PCV_AUDIT_ACTOR_SYSTEM", code("src/modules/ai/self_healing.c"))
        self.assertIn(".actor = own->actor", code("src/modules/dispatcher/handler_backup.c"))
        self.assertIn('.origin = "vm.snapshot.rollback", .actor = actor', code("src/modules/dispatcher/handler_snapshot.c"))

    def test_graceful_stop_keeps_actor_copy(self):
        l = code("src/modules/dispatcher/handler_vm_lifecycle.c")
        self.assertIn("c->actor = g_strdup(actor);", body(l, "gboolean pcv_vm_graceful_stop_submit("))
        self.assertIn('pcv_audit_log(c->actor, "vm.stop"', body(l, "static void _graceful_stop_done("))


if __name__ == "__main__":
    unittest.main()
