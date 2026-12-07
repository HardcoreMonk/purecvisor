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
#include <string.h>
typedef struct _UdsServer UdsServer;
#define PCV_MAX_IFACE_NAME 15
#define PURE_RPC_ERR_INVALID_PARAMS (-32602)
#define PURE_RPC_ERR_ZFS_OPERATION (-32000)
static const gchar *pcv_rpc_params_get_string(JsonObject *o, const gchar *k)
{
    JsonNode *n = o ? json_object_get_member(o, k) : NULL;
    return n && JSON_NODE_HOLDS_VALUE(n) && json_node_get_value_type(n) == G_TYPE_STRING ? json_node_get_string(n) : NULL;
}
static gboolean pcv_spawn_sync(const gchar * const *argv, gchar **o, gchar **e, GError **err)
{ (void)o; (void)e; (void)err; printf("SPAWN %s %s\n", argv[0], argv[5]); return FALSE; }
static gchar *pure_rpc_build_error_response(const gchar *id, int code, const gchar *m)
{ (void)id; return g_strdup_printf("ERROR %d %s", code, m); }
static gchar *pure_rpc_build_success_response(const gchar *id, JsonNode *n)
{ (void)id; json_node_unref(n); return g_strdup("OK"); }
static void pure_uds_server_send_response(UdsServer *s, GSocketConnection *c, const gchar *r)
{ (void)s; (void)c; puts(r); }
'''
MAIN = r'''
int main(int argc, char **argv)
{
    (void)argc;
    JsonParser *parser = json_parser_new();
    g_assert(json_parser_load_from_data(parser, argv[1], -1, NULL));
    handle_network_qos_get(json_node_get_object(json_parser_get_root(parser)), "1", NULL, NULL);
    g_object_unref(parser);
    return 0;
}
'''


class QosGetInterface(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        manager = (ROOT / "src/modules/network/network_manager.c").read_text()
        manager = manager.replace("void handle_network_qos_get(", "void\nhandle_network_qos_get(")
        validator = (ROOT / "src/utils/pcv_validate.c").read_text()
        validator = validator.replace("gboolean pcv_validate_iface_name(", "gboolean\npcv_validate_iface_name(")
        source = "\n".join([PREAMBLE, extract_function(validator, "pcv_validate_iface_name"),
                            extract_function(manager, "handle_network_qos_get"), MAIN])
        cls.temp = tempfile.TemporaryDirectory()
        path = Path(cls.temp.name)
        (path / "t.c").write_text(source)
        flags = shlex.split(subprocess.check_output(["pkg-config", "--cflags", "--libs", "json-glib-1.0", "gio-2.0"], text=True))
        subprocess.run(shlex.split(os.environ.get("CC", "cc")) + ["-o", str(path / "t"), str(path / "t.c")] + flags,
                       check=True)
        cls.binary = str(path / "t")

    @classmethod
    def tearDownClass(cls):
        cls.temp.cleanup()

    def call(self, params):
        return subprocess.run([self.binary, json.dumps(params)], capture_output=True, text=True, timeout=20,
                              check=True).stdout.splitlines()

    def test_valid_name_reaches_tc(self):
        self.assertEqual(self.call({"interface": "vnet0.5"})[0], "SPAWN tc vnet0.5")

    def test_other_values_are_refused_before_tc(self):
        for params in ({"interface": "-x"}, {"interface": "a b"}, {"interface": "../x"}, {"interface": ""},
                       {"interface": "abcdefghijklmnopq"}, {"interface": 7}, {}):
            with self.subTest(params=params):
                lines = self.call(params)
                self.assertFalse([line for line in lines if line.startswith("SPAWN")], lines)
                self.assertTrue(lines[-1].startswith("ERROR -32602 "), lines)


if __name__ == "__main__":
    unittest.main()
