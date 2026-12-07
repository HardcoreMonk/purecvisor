#!/usr/bin/env python3
                                                                                                             
                                                                                            
                                                                                               
                                                                               
                                                             
import re
import resource
import shlex
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

PREAMBLE = r'''
#include <gio/gio.h>
#include <json-glib/json-glib.h>
#include <stdio.h>
#include <string.h>
typedef struct _UdsServer UdsServer;
#define PURE_RPC_ERR_INVALID_PARAMS (-32602)
#define PURE_RPC_ERR_CONFLICT (-32002)
#define PURE_RPC_ERR_FORBIDDEN (-32006)
#define PURE_RPC_ERR_ZFS_OPERATION (-32000)
#define PCV_VM_START_SUBMITTED 0
#define PCV_RES_BRIDGE 7
typedef struct { const gchar *vm_id; gint numa_node; guint vcpu_count; const gchar *bridge_name; const gchar *origin; } PcvVmStartRequest;
static const char *gate_mode = "allow";   /* allow | deny */
gchar *pure_rpc_build_error_response(const gchar *id, int code, const gchar *message)
{ (void)id; return g_strdup_printf("error %d %s", code, message ? message : ""); }
gchar *pure_rpc_build_success_response(const gchar *id, JsonNode *node)
{ (void)id; json_node_free(node); return g_strdup("accepted"); }
void pure_uds_server_send_response(UdsServer *s, GSocketConnection *c, const gchar *text)
{ (void)s; (void)c; printf("response %s\n", text); }
gboolean pcv_vpc_bridge_is_managed(const gchar *name)
{ printf("managed? %s\n", name); return g_strcmp0(name, "pcvsmanaged0") == 0; }
gboolean pcv_res_gate(JsonObject *params, GSocketConnection *conn, const gchar *method, const gchar *param, int kind,
                      const gchar *value, gchar **effective, void **pin, const gchar *rpc_id, UdsServer *server)
{
    (void)params; (void)effective; (void)pin;
    printf("gate %s %s %d %s\n", method, param, kind, value);
    if (strcmp(gate_mode, "deny") != 0) return TRUE;
    g_autofree gchar *e = pure_rpc_build_error_response(rpc_id, PURE_RPC_ERR_FORBIDDEN, "denied by gate");
    pure_uds_server_send_response(server, conn, e);
    return FALSE;
}
static int _vm_start_prepare(const PcvVmStartRequest *req, void *a, void *b, GTask **task, gchar **err, gint *code, void *c)
{
    (void)a; (void)b; (void)task; (void)code; (void)c;
    printf("prepare bridge=[%s]\n", req->bridge_name ? req->bridge_name : "(null)");
    *err = g_strdup("stop-after-prepare");
    return 1;
}
static void vm_start_worker_thread(GTask *t, gpointer s, gpointer d, GCancellable *c) { (void)t; (void)s; (void)d; (void)c; }
'''

MAIN = r'''
int main(int argc, char **argv)
{
    gate_mode = argv[2];
    JsonParser *parser = json_parser_new();
    if (!json_parser_load_from_data(parser, argv[1], -1, NULL)) return 2;
    handle_vm_start_request(json_node_get_object(json_parser_get_root(parser)), "1", NULL, NULL);
    g_object_unref(parser);
    return 0;
}
'''


class VmStartBridgeGate(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        handler = (ROOT / "src/modules/dispatcher/handler_vm_start.c").read_text()
        validate = (ROOT / "src/utils/pcv_validate.c").read_text()
        limit = re.search(r"(?m)^#define\s+PCV_MAX_BRIDGE_NAME\s+\d+",
                          (ROOT / "src/utils/pcv_validate.c").read_text() + (ROOT / "src/utils/pcv_validate.h").read_text()
                          + (ROOT / "include/purecvisor/pcv_validate.h").read_text())
        source = "\n".join([PREAMBLE, limit[0], whole_function(validate, "static gboolean is_safe_token("),
                            whole_function(validate, "gboolean pcv_validate_bridge_name("),
                            whole_function(handler, "void handle_vm_start_request(JsonObject *params"), MAIN])
        path = Path(cls.tmp.name) / "probe.c"
        path.write_text(source)
        cls.binary = Path(cls.tmp.name) / "probe"
        flags = shlex.split(subprocess.check_output(["pkg-config", "--cflags", "--libs", "gio-2.0", "json-glib-1.0"], text=True))
        result = subprocess.run(["gcc", "-std=gnu23", "-Wall", "-Werror", "-Wno-unused-function", "-o", str(cls.binary), str(path)]
                                + flags, capture_output=True, text=True, timeout=120)
        if result.returncode:
            raise AssertionError(result.stderr)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def run_probe(self, params, gate="allow"):
        result = subprocess.run([str(self.binary), params, gate], capture_output=True, text=True, timeout=30,
                                preexec_fn=lambda: resource.setrlimit(resource.RLIMIT_CORE, (1, 1)))
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        return result.stdout.splitlines()

    def assert_rejected(self, lines, code):
        self.assertTrue(any(l.startswith(f"response error {code} ") for l in lines), lines)
        self.assertFalse(any(l.startswith("prepare") for l in lines), lines)

    def test_vpc_managed_bridge_is_refused_for_every_role(self):
        for extra in ("", ',"_pcv_caller_role":2', ',"_pcv_caller_role":1'):
            lines = self.run_probe('{"vm_id":"v1","bridge_name":"pcvsmanaged0"' + extra + "}")
            self.assert_rejected(lines, -32002)
            self.assertFalse(any(l.startswith("gate ") for l in lines), lines)                            

    def test_invalid_bridge_name_is_refused_first(self):
        for bad in ("a b", "x" * 17, "br/0", "br'0"):
            lines = self.run_probe('{"vm_id":"v1","bridge_name":"%s"}' % bad)
            self.assert_rejected(lines, -32602)
            self.assertFalse(any(l.startswith(("managed?", "gate ")) for l in lines), lines)

    def test_non_string_bridge_name_is_refused(self):
        for raw in ("5", "true", "null", '["virbr0"]'):
            self.assert_rejected(self.run_probe('{"vm_id":"v1","bridge_name":%s}' % raw), -32602)

    def test_resource_gate_denial_stops_before_prepare(self):
        lines = self.run_probe('{"vm_id":"v1","bridge_name":"br-plain"}', "deny")
        self.assert_rejected(lines, -32006)
        self.assertIn("gate vm.start bridge_name 7 br-plain", lines)

    def test_allowed_bridge_reaches_prepare_unchanged(self):
        lines = self.run_probe('{"vm_id":"v1","bridge_name":"br-plain"}')
        self.assertEqual([l for l in lines if l.startswith(("managed?", "gate ", "prepare"))],
                         ["managed? br-plain", "gate vm.start bridge_name 7 br-plain", "prepare bridge=[br-plain]"])

    def test_no_bridge_means_no_checks(self):
        for params in ('{"vm_id":"v1"}', '{"vm_id":"v1","bridge_name":""}'):
            lines = self.run_probe(params)
            self.assertIn("prepare bridge=[]", lines)
            self.assertFalse(any(l.startswith(("managed?", "gate ")) for l in lines), lines)


def whole_function(source, head):
                                                    
    start = source.index(head)
    return source[start:source.index("\n}\n", start) + 3]


if __name__ == "__main__":
    unittest.main()
