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
#define PURE_RPC_ERR_ZFS_OPERATION (-32000)
static int fail_spawn;
static const gchar *pcv_rpc_params_get_string(JsonObject *o, const gchar *k)
{
    JsonNode *n = json_object_get_member(o, k);
    return n && JSON_NODE_HOLDS_VALUE(n) && json_node_get_value_type(n) == G_TYPE_STRING ? json_node_get_string(n) : NULL;
}
static gchar *pure_rpc_build_error_response(const gchar *id, int code, const gchar *message)
{ (void)id; return g_strdup_printf("ERROR %d %s", code, message); }
static gchar *pure_rpc_build_success_response(const gchar *id, JsonNode *node)
{ (void)id; json_node_unref(node); return g_strdup("OK"); }
static void pure_uds_server_send_response(UdsServer *s, GSocketConnection *c, const gchar *r)
{ (void)s; (void)c; puts(r); }
static gboolean pcv_spawn_sync(const gchar * const *argv, gchar **out, gchar **err, GError **error)
{
    (void)out; (void)err;
    printf("ARGV");
    for (int i = 0; argv[i]; i++) printf("\x1f%s", argv[i]);
    printf("\n");
    if (fail_spawn)
        g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_FAILED, "zpool: /dev/sdb is part of active pool 'other'");
    return !fail_spawn;
}
'''

MAIN = r'''
int main(int argc, char **argv)
{
    (void)argc;
    fail_spawn = g_str_equal(argv[2], "fail");
    JsonParser *parser = json_parser_new();
    g_assert(json_parser_load_from_data(parser, argv[1], -1, NULL));
    handle_storage_pool_create_request(json_node_get_object(json_parser_get_root(parser)), "1", NULL, NULL);
    g_object_unref(parser);
    return 0;
}
'''


class PoolCreate(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        driver = (ROOT / "src/modules/storage/zfs_driver.c").read_text()
        handler = (ROOT / "src/modules/dispatcher/handler_storage.c").read_text()
                                                              
        driver = driver.replace("gboolean purecvisor_zfs_create_pool(", "gboolean\npurecvisor_zfs_create_pool(")
        handler = handler.replace("void handle_storage_pool_create_request(", "void\nhandle_storage_pool_create_request(")
        source = "\n".join([PREAMBLE, extract_function(driver, "purecvisor_zfs_create_pool"),
                            extract_function(handler, "_pool_vdev_type_allowed"),
                            extract_function(handler, "handle_storage_pool_create_request"), MAIN])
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

    def call(self, params, mode="ok"):
        out = subprocess.run([self.binary, json.dumps(params), mode], capture_output=True, text=True, timeout=20,
                             check=True).stdout.splitlines()
        argvs = [line.split("\x1f")[1:] for line in out if line.startswith("ARGV")]
        return argvs, [line for line in out if not line.startswith("ARGV")]

    def test_no_force_flag(self):
        argvs, replies = self.call({"name": "datapool", "vdev_type": "mirror", "disks": ["/dev/sdb", "/dev/sdc"]})
        self.assertEqual(argvs, [["zpool", "create", "-o", "ashift=12", "-O", "compression=lz4", "-O", "atime=off",
                                  "datapool", "mirror", "/dev/sdb", "/dev/sdc"]])
        self.assertEqual(replies, ["OK"])

    def test_zpool_refusal_reaches_caller(self):
        argvs, replies = self.call({"name": "datapool", "disks": ["/dev/sdb"]}, "fail")
        self.assertEqual(len(argvs), 1, "거절 뒤에 강제로 다시 부르지 않는다")
        self.assertEqual(replies, ["ERROR -32000 zpool: /dev/sdb is part of active pool 'other'"])

    def test_option_like_words_never_reach_zpool(self):
        for params in ({"name": "datapool", "disks": ["-f", "/dev/sdb"]}, {"name": "datapool", "disks": ["/dev/sdb", "-f"]},
                       {"name": "-f", "disks": ["/dev/sdb"]}, {"name": "datapool", "disks": ["--force"]}):
            with self.subTest(params=params):
                argvs, replies = self.call(params)
                self.assertEqual(argvs, [])
                self.assertTrue(replies and replies[0].startswith("ERROR -32602 "), replies)


if __name__ == "__main__":
    unittest.main()
