#!/usr/bin/env python3
                                                                                        
                                                                  
                                                                  
                                                                         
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
#include <time.h>
typedef struct _UdsServer UdsServer;
#define PURE_RPC_ERR_INTERNAL_ERROR (-32603)
static gboolean copy_ok;
static gboolean pcv_spawn_sync(const gchar * const *argv, gchar **out, gchar **err_out, GError **error)
{
    (void)out; (void)err_out;
    printf("RUN %s %s\n", argv[0], argv[1]);
    printf("DST %s\n", argv[2]);
    if (!copy_ok) g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_FAILED, "cp: No space left on device");
    return copy_ok;
}
static gchar *pure_rpc_build_error_response(const gchar *id, int code, const gchar *m)
{ (void)id; return g_strdup_printf("ERROR %d %s", code, m); }
static gchar *pure_rpc_build_success_response(const gchar *id, JsonNode *n)
{ (void)id; gchar *r = g_strdup_printf("OK %s", json_node_get_string(n)); json_node_unref(n); return r; }
static void pure_uds_server_send_response(UdsServer *s, GSocketConnection *c, const gchar *r)
{ (void)s; (void)c; puts(r); }
/* 처리기의 remove 는 가짜다 — 받은 경로만 적고 호스트 파일은 지우지 않는다(root 로 돌려도 같다). */
static int fake_remove(const char *path) { printf("REMOVE %s\n", path); return 0; }
#define remove(path) fake_remove(path)
'''
MAIN = r'''
int main(int argc, char **argv)
{
    (void)argc;
    copy_ok = strcmp(argv[1], "ok") == 0;
    handle_config_backup(NULL, "1", NULL, NULL);
    return 0;
}
'''


class ConfigBackupResult(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        handler = (ROOT / "src/modules/dispatcher/handler_daemon.c").read_text()
        handler = handler.replace("void handle_config_backup(", "void\nhandle_config_backup(")
        source = "\n".join([PREAMBLE, extract_function(handler, "handle_config_backup"), MAIN])
        cls.temp = tempfile.TemporaryDirectory()
        path = Path(cls.temp.name)
        (path / "t.c").write_text(source)
        flags = shlex.split(subprocess.check_output(
            ["pkg-config", "--cflags", "--libs", "gio-2.0", "json-glib-1.0"], text=True))
        subprocess.run(shlex.split(os.environ.get("CC", "cc")) + ["-o", str(path / "t"), str(path / "t.c")] + flags,
                       check=True)
        cls.binary = str(path / "t")

    @classmethod
    def tearDownClass(cls):
        cls.temp.cleanup()

    def run_handler(self, mode):
        return subprocess.run([self.binary, mode], capture_output=True, text=True, check=True, timeout=30).stdout.splitlines()

    def test_copy_success_returns_backup_path(self):
        lines = self.run_handler("ok")
        self.assertEqual(lines[0], "RUN cp /etc/purecvisor/daemon.conf")
        self.assertRegex(lines[-1], r"^OK /var/lib/purecvisor/daemon\.conf\.\d+$")
        self.assertFalse([line for line in lines if line.startswith("REMOVE ")], "성공한 사본은 지우지 않는다")

    def test_copy_failure_is_an_error(self):
        lines = self.run_handler("fail")
        self.assertEqual(lines[-1], "ERROR -32603 Config backup failed: cp: No space left on device")
        self.assertFalse([line for line in lines if line.startswith("OK ")])
                                   
        self.assertEqual(lines[0], "RUN cp /etc/purecvisor/daemon.conf")
        removed = [line.split(" ", 1)[1] for line in lines if line.startswith("REMOVE ")]
        self.assertEqual(len(removed), 1, lines)
        self.assertEqual(removed, [lines[1].split(" ", 1)[1]])


if __name__ == "__main__":
    unittest.main()
