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
typedef struct _UdsServer UdsServer;
#define PURE_RPC_ERR_INVALID_PARAMS (-32602)
static gchar *pure_rpc_build_error_response(const gchar *id, int code, const gchar *message)
{ (void)id; return g_strdup_printf("ERROR %d %s", code, message); }
static void pure_uds_server_send_response(UdsServer *s, GSocketConnection *c, const gchar *r)
{ (void)s; (void)c; puts(r); }
'''

MAIN = r'''
int main(int argc, char **argv)
{
    (void)argc;
    JsonParser *parser = json_parser_new();
    g_assert(json_parser_load_from_data(parser, argv[2], -1, NULL));
    const char *mode = g_str_equal(argv[1], "-") ? NULL : argv[1];
    puts(network_dhcp_refuse_user_dns(mode, json_node_get_object(json_parser_get_root(parser)), "1", NULL, NULL)
         ? "REFUSED" : "ACCEPTED");
    g_object_unref(parser);
    return 0;
}
'''


class UserDns(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        dhcp = (ROOT / "src/modules/network/network_dhcp.c").read_text()
        source = "\n".join([PREAMBLE, extract_function(dhcp, "network_dhcp_refuse_user_dns"), MAIN])
        cls.temp = tempfile.TemporaryDirectory()
        path = Path(cls.temp.name)
        (path / "t.c").write_text(source)
        flags = shlex.split(subprocess.check_output(["pkg-config", "--cflags", "--libs", "json-glib-1.0", "gio-2.0"], text=True))
        built = subprocess.run([os.environ.get("CC", "gcc-14"), "-std=gnu23", "-D_GNU_SOURCE", "-Wall", "-Wextra", "-Werror",
                                str(path / "t.c"), "-o", str(path / "t"), *flags], capture_output=True, text=True)
        if built.returncode:
            raise AssertionError(built.stderr)
        cls.binary = str(path / "t")

    @classmethod
    def tearDownClass(cls):
        cls.temp.cleanup()

    def judge(self, mode, params):
        return subprocess.run([self.binary, mode or "-", json.dumps(params)], capture_output=True, text=True, timeout=20,
                              check=True).stdout.splitlines()

    def test_nat_and_isolated_with_dns_are_refused(self):
        for mode in ("nat", None, "isolated"):                                               
            with self.subTest(mode=mode):
                lines = self.judge(mode, {"dns_enabled": True, "upstream_dns": "1.1.1.1"})
                self.assertEqual(lines[-1], "REFUSED")
                self.assertTrue(lines[0].startswith("ERROR -32602 ") and "dns_enabled" in lines[0], lines)

    def test_other_requests_pass(self):
        for mode, params in (("nat", {}), ("nat", {"dns_enabled": False}), (None, {}),
                             ("isolated", {}), ("routed", {"dns_enabled": True}),
                             ("bridge", {"dns_enabled": True})):
            with self.subTest(mode=mode, params=params):
                self.assertEqual(self.judge(mode, params), ["ACCEPTED"])

    def test_handler_asks_before_accepting(self):
        manager = (ROOT / "src/modules/network/network_manager.c").read_text()
        start = manager.index("void handle_network_create_request(")
        body = manager[start:manager.index("\nvoid handle_network_delete_request(", start)]
        self.assertEqual(body.count("network_dhcp_refuse_user_dns("), 1)
        call = body.index("network_dhcp_refuse_user_dns(")
        self.assertLess(call, body.index("g_new0(NetworkCtx"), "접수 컨텍스트를 만들기 전에 거부한다")
        self.assertIn("network_dhcp_refuse_user_dns(mode_raw, params, rpc_id, server, connection)) return;", body)


if __name__ == "__main__":
    unittest.main()
