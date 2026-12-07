#!/usr/bin/env python3
                                                                                              
                                                                   
                                    
                                                   
                                                                
import json
import os
import shlex
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts" / "tests"))
from test_vm_delete_nvram import extract_function              

PREAMBLE = r'''
#include <gio/gio.h>
#include <json-glib/json-glib.h>
#include <stdio.h>
#include <stdlib.h>
typedef struct _UdsServer UdsServer;
typedef enum { PCV_ROLE_VIEWER = 0, PCV_ROLE_OPERATOR = 1, PCV_ROLE_ADMIN = 2 } PcvRole;
#define PURE_RPC_ERR_INVALID_PARAMS (-32602)
#define PURE_RPC_ERR_FORBIDDEN (-32006)
typedef struct { gint role; gchar *subject; gchar *tenant; } PcvResCaller;
typedef enum { PCV_RES_ALLOW, PCV_RES_DENY_NO_TENANT, PCV_RES_DENY_NOT_ALLOWED } PcvResDecision;
static void pcv_res_caller_init(PcvResCaller *c, JsonObject *p, GSocketConnection *conn)
{
    (void)p; (void)conn;
    c->role = atoi(getenv("T_ROLE"));
    c->subject = g_strdup("u1");
    c->tenant = getenv("T_TENANT") ? g_strdup(getenv("T_TENANT")) : NULL;
}
static void pcv_res_caller_clear(PcvResCaller *c) { g_free(c->subject); g_free(c->tenant); }
typedef struct { int min_mbps, max_mbps; } PcvQosTenantSla;
static gboolean pcv_qos_tenant_sla_get(const gchar *t, PcvQosTenantSla *s)
{ printf("LOOKUP %s\n", t); s->min_mbps = 1; s->max_mbps = 2; return TRUE; }
static const gchar *pcv_disp_json_string_member(JsonObject *o, const gchar *k)
{
    JsonNode *n = json_object_get_member(o, k);
    return n && JSON_NODE_HOLDS_VALUE(n) && json_node_get_value_type(n) == G_TYPE_STRING ? json_node_get_string(n) : NULL;
}
static gboolean pcv_validate_vm_name(const gchar *s) { return s && !strchr(s, '/') && !strchr(s, ' '); }
static gchar *pure_rpc_build_error_response(const gchar *id, int code, const gchar *m)
{ (void)id; return g_strdup_printf("ERROR %d %s", code, m); }
static gchar *pure_rpc_build_success_response(const gchar *id, JsonNode *n)
{ (void)id; g_autofree gchar *t = json_to_string(n, FALSE); json_node_unref(n); return g_strdup_printf("OK %s", t); }
static void pure_uds_server_send_response(UdsServer *s, GSocketConnection *c, const gchar *r)
{ (void)s; (void)c; puts(r); }
static void pcv_audit_log(const gchar *u, const gchar *m, const gchar *t, const gchar *r, int e, long d, const gchar *ip)
{ (void)d; (void)ip; printf("AUDIT %s %s %s %s %d\n", u, m, t, r, e); }
'''
MAIN = r'''
int main(int argc, char **argv)
{
    (void)argc;
    JsonParser *parser = json_parser_new();
    g_assert(json_parser_load_from_data(parser, argv[1], -1, NULL));
    handle_qos_tenant_get(json_node_get_object(json_parser_get_root(parser)), "1", NULL, NULL);
    g_object_unref(parser);
    return 0;
}
'''


class QosTenantScope(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        text = (ROOT / "src/modules/dispatcher/handler_qos.c").read_text()
        text = text.replace("void handle_qos_tenant_get(", "void\nhandle_qos_tenant_get(")
        gate = (ROOT / "src/modules/resource/resource_gate.c").read_text()                           
        gate = gate.replace("\nPcvResDecision pcv_res_check_tenant_name(", "\nPcvResDecision\npcv_res_check_tenant_name(")
        source = "\n".join([PREAMBLE, "#include <string.h>", extract_function(gate, "pcv_res_check_tenant_name"),
                            extract_function(text, "handle_qos_tenant_get"), MAIN])
        cls.temp = tempfile.TemporaryDirectory()
        path = Path(cls.temp.name)
        (path / "t.c").write_text(source)
        flags = shlex.split(subprocess.check_output(["pkg-config", "--cflags", "--libs", "json-glib-1.0", "gio-2.0"], text=True))
        built = subprocess.run([os.environ.get("CC", "gcc-14"), "-std=gnu23", "-D_GNU_SOURCE", "-Wall", "-Werror",
                                "-Wno-unused-function", "-include", "string.h", str(path / "t.c"), "-o", str(path / "t"), *flags],
                               capture_output=True, text=True)
        if built.returncode:
            raise AssertionError(built.stderr)
        cls.binary = str(path / "t")

    @classmethod
    def tearDownClass(cls):
        cls.temp.cleanup()

    def call(self, role, tenant, target="alpha"):
        env = {**os.environ, "T_ROLE": str(role)}
        env.pop("T_TENANT", None)
        if tenant is not None:
            env["T_TENANT"] = tenant
        return subprocess.run([self.binary, json.dumps({"tenant": target})], env=env, capture_output=True, text=True,
                              timeout=20, check=True).stdout.splitlines()

    def test_own_tenant_and_admin_read(self):
        for role, tenant in ((0, "alpha"), (1, "alpha"), (2, None), (2, "beta")):
            with self.subTest(role=role, tenant=tenant):
                lines = self.call(role, tenant)
                self.assertEqual(lines[0], "LOOKUP alpha")
                self.assertTrue(lines[-1].startswith("OK ") and '"status":"ok"' in lines[-1], lines)

    def test_other_or_no_tenant_denied_before_lookup(self):
        for role, tenant in ((0, "beta"), (1, "beta"), (0, None), (1, None), (0, "alph"), (0, "alpha2")):
            with self.subTest(role=role, tenant=tenant):
                lines = self.call(role, tenant)
                self.assertFalse([l for l in lines if l.startswith("LOOKUP")], "거절은 저장소 조회보다 앞이다")
                self.assertTrue(lines[-1].startswith("ERROR -32006 "), lines)
                self.assertIn("AUDIT u1 qos.tenant.get alpha denied -32006", lines)

    def test_invalid_name_still_invalid_params(self):
        self.assertTrue(self.call(2, None, "a/b")[-1].startswith("ERROR -32602 "))


if __name__ == "__main__":
    unittest.main()
