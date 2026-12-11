#!/usr/bin/env python3
                                                                                          
                                                                                
                                                                       
                                                                
import os
import resource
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
#include <stdio.h>
#include <string.h>
#define BACKUP_LOG_DOM "backup"
#define PCV_LOG_WARN(component, ...) ((void)snprintf(NULL, 0, __VA_ARGS__))
#define PCV_LOG_INFO(component, ...) ((void)snprintf(NULL, 0, __VA_ARGS__))
/* argv[1]: 전송 결과(ok|fail). argv[2]: 원격 확인 결과(found|empty|fail|no-argv). argv[3]: 원격 보존 개수. */
static const char *fake_send, *fake_verify;
static int fake_retention;
static gboolean pcv_validate_vm_name(const gchar *s) { return s != NULL; }
static gboolean pcv_validate_remote_host(const gchar *s) { return s != NULL; }
static gboolean pcv_validate_ssh_user(const gchar *s) { return s != NULL; }
static const gchar *pcv_config_get_ssh_user(void) { return "repl"; }
static const gchar *pcv_config_get_zvol_pool(void) { return "tank/vms"; }
static gint pcv_config_get_int(const gchar *g, const gchar *k, gint fallback)
{ (void)g; return g_str_equal(k, "remote_retention") ? fake_retention : fallback; }
static gboolean _vm_backup_try_lock(const gchar *vm) { (void)vm; puts("LOCK"); return TRUE; }
static void _vm_backup_unlock(const gchar *vm) { (void)vm; puts("UNLOCK"); }
static gboolean pcv_repl_hostkey_probe(const gchar *u, const gchar *h, GError **e) { (void)u; (void)h; (void)e; return TRUE; }
static GPtrArray *_list_all_snapshots(const gchar *vm)
{
    (void)vm;
    GPtrArray *a = g_ptr_array_new_with_free_func(g_free);
    g_ptr_array_add(a, g_strdup("tank/vms/web@s1"));
    g_ptr_array_add(a, g_strdup("tank/vms/web@s2"));
    return a;
}
static const char *fake_mode;   /* argv[4]: inc(기본)|full — 원격에 증분 기준 스냅숏이 있는가 */
static gboolean _remote_snapshot_exists(const gchar *u, const gchar *h, const gchar *s, GError **e)
{ (void)u; (void)h; (void)s; (void)e; return !(fake_mode && g_str_equal(fake_mode, "full")); }
static GStrv pcv_repl_ssh_argv(const gchar *u, const gchar *h, const gchar * const *cmd)
{
    gboolean verify = g_str_equal(cmd[0], "zfs");   /* 확인 명령은 zfs list, 수신은 sudo zfs recv */
    if (!verify && cmd[1] && g_str_equal(cmd[1], "zfs") && cmd[2] && g_str_equal(cmd[2], "recv")) {
        gchar *rj = g_strjoinv(" ", (gchar **)cmd);
        printf("RECV %s\n", rj);
        g_free(rj);
    }
    if (verify && g_str_equal(fake_verify, "no-argv")) return NULL;
    GStrvBuilder *b = g_strv_builder_new();
    g_strv_builder_add(b, "fake-ssh");
    g_strv_builder_add(b, h);
    (void)u;
    for (; *cmd; cmd++) g_strv_builder_add(b, *cmd);
    GStrv out = g_strv_builder_end(b);
    g_strv_builder_unref(b);
    return out;
}
static gboolean pcv_spawn_sync(const gchar * const *argv, gchar **out, gchar **err_out, GError **error)
{
    (void)err_out;
    gchar *joined = g_strjoinv(" ", (gchar **)argv);
    printf("VERIFY %s\n", joined);
    g_free(joined);
    if (g_str_equal(fake_verify, "fail")) {
        g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_FAILED, "ssh exit 255");
        return FALSE;
    }
    if (out) *out = g_strdup(g_str_equal(fake_verify, "empty") ? "" : "tank/vms/web@s2\n");
    return TRUE;
}
static gboolean pcv_spawn_pipe_sync(const gchar * const *p, const gchar * const *c, gchar **out, gchar **err_out, GError **error)
{
    (void)p; (void)c; (void)out; (void)err_out;
    puts("SEND");
    if (g_str_equal(fake_send, "ok")) return TRUE;
    if (g_str_equal(fake_send, "broken")) {   /* 큰 스트림: 수신이 거절하고 끊어 splice 가 Broken pipe — 사유는 stderr 에만 */
        if (err_out) *err_out = g_strdup_printf("%0480d\ncannot receive new filesystem stream: destination 'tank/vms/web' exists\nmust specify -F to overwrite it\n", 0);   /* 앞에 sshd 배너 480B — 사유가 뒤 300B 안에 들어야 한다 */
        g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_FAILED, "Error writing to file descriptor: Broken pipe");
        return FALSE;
    }
    if (g_str_equal(fake_send, "modified")) {
        if (err_out) *err_out = g_strdup("cannot receive incremental stream: destination tank/vms/web has been modified since most recent snapshot");
        g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_FAILED, "recv rc 1");
        return FALSE;
    }
    g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_FAILED, "recv broke");
    return FALSE;
}
enum { PCV_REPL_HOSTKEY_ERROR_MISMATCH = 2 };
static int pcv_repl_classify_ssh_stderr(const gchar *s) { (void)s; return 0; }
static void pcv_repl_set_ssh_error(GError **e, const gchar *h, const gchar *s) { (void)e; (void)h; (void)s; }
static void _enforce_remote_retention(const gchar *pool, const gchar *vm, const gchar *h, const gchar *u, gint keep)
{ (void)pool; (void)vm; (void)h; (void)u; printf("PRUNE keep=%d\n", keep); }
'''
MAIN = r'''
int main(int argc, char **argv)
{
    fake_send = argv[1]; fake_verify = argv[2]; fake_retention = atoi(argv[3]); fake_mode = argc > 4 ? argv[4] : "inc";
    GError *error = NULL;
    gboolean ok = pcv_backup_replicate("web", "peer.example", "repl", &error);
    printf("RESULT ok=%d\n", ok);
    if (error) printf("ERROR %d %s\n", error->code, error->message);
    g_clear_error(&error);
    return 0;
}
'''


def _no_core_dump():
    try: resource.setrlimit(resource.RLIMIT_CORE, (1, 1))
    except (ValueError, OSError): resource.setrlimit(resource.RLIMIT_CORE, (0, 0))


class ReplicateVerify(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        build = tempfile.TemporaryDirectory(prefix="pcv-repl-verify-")
        cls.addClassCleanup(build.cleanup)
        source = Path(os.environ.get("PCV_REPL_BACKUP_SOURCE", ROOT / "src/modules/backup/backup_scheduler.c")).read_text()
        replicate = source[source.index("gboolean pcv_backup_replicate("):]
        replicate = replicate[:replicate.index("\n}\n") + 3]
        code = ["#include <stdlib.h>", PREAMBLE, extract_function(source, "_verify_replication"), _summary_src(), replicate, MAIN]
        unit = Path(build.name) / "unit.c"
        unit.write_text("\n".join(code))
        cls.binary = Path(build.name) / "unit"
        flags = shlex.split(subprocess.check_output(["pkg-config", "--cflags", "--libs", "gio-2.0"], text=True))
        built = subprocess.run([os.environ.get("CC", "gcc-14"), "-std=gnu23", "-D_GNU_SOURCE", "-Wall", "-Wextra", "-Werror",
                                "-Wno-unused-parameter", str(unit), "-o", str(cls.binary), *flags],
                               capture_output=True, text=True, timeout=60)
        if built.returncode:
            raise RuntimeError(built.stdout + built.stderr)

    def run_replicate(self, send="ok", verify="found", retention=3):
        result = subprocess.run([str(self.binary), send, verify, str(retention)], capture_output=True, text=True,
                                timeout=20, preexec_fn=_no_core_dump)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        return result.stdout.splitlines()

    def test_confirmed_copy_succeeds_and_then_prunes_the_remote(self):
        lines = self.run_replicate()
        self.assertIn("RESULT ok=1", lines, lines)
        self.assertIn("VERIFY fake-ssh peer.example zfs list -H -o name -t snapshot tank/vms/web@s2", lines, lines)
        self.assertEqual(lines[-3:], ["PRUNE keep=3", "UNLOCK", "RESULT ok=1"], lines)

    def test_unconfirmed_copy_is_a_failed_replication(self):
                                                                 
        for verify in ("fail", "empty", "no-argv"):
            with self.subTest(verify=verify):
                lines = self.run_replicate(verify=verify)
                self.assertIn("SEND", lines, lines)
                self.assertIn("RESULT ok=0", lines, lines)
                errors = [line for line in lines if line.startswith("ERROR ")]
                self.assertEqual(len(errors), 1, lines)
                                                          
                self.assertIn("was sent but the remote snapshot could not be confirmed", errors[0])
                self.assertIn("tank/vms/web@s2", errors[0])
                self.assertIn("peer.example", errors[0])
                self.assertIn("UNLOCK", lines, lines)

    def test_unconfirmed_copy_does_not_prune_remote_snapshots(self):
        lines = self.run_replicate(verify="empty")
        self.assertFalse(any(line.startswith("PRUNE") for line in lines), lines)

    def test_failed_transfer_keeps_its_own_error_and_is_not_verified(self):
        lines = self.run_replicate(send="fail")
        self.assertIn("RESULT ok=0", lines, lines)
        self.assertFalse(any(line.startswith(("VERIFY", "PRUNE")) for line in lines), lines)
        self.assertTrue(any("replication failed" in line and "recv broke" in line for line in lines), lines)


def _summary_src() -> str:
                                                                                             
    return extract_function((ROOT / "src/modules/backup/replication_hostkey.c").read_text(), "pcv_repl_stderr_summary")


def _build_unit(source: str) -> Path:
                                                                               
    build = tempfile.TemporaryDirectory(prefix="pcv-repl-recv-")
    _KEEP.append(build)
    replicate = source[source.index("gboolean pcv_backup_replicate("):]
    replicate = replicate[:replicate.index("\n}\n") + 3]
    code = ["#include <stdlib.h>", PREAMBLE, extract_function(source, "_verify_replication"), _summary_src(), replicate, MAIN]
    unit = Path(build.name) / "unit.c"
    unit.write_text("\n".join(code))
    binary = Path(build.name) / "unit"
    flags = shlex.split(subprocess.check_output(["pkg-config", "--cflags", "--libs", "gio-2.0"], text=True))
    built = subprocess.run([os.environ.get("CC", "gcc-14"), "-std=gnu23", "-D_GNU_SOURCE", "-Wall", "-Wextra", "-Werror",
                            "-Wno-unused-parameter", str(unit), "-o", str(binary), *flags], capture_output=True, text=True, timeout=60)
    if built.returncode:
        raise RuntimeError(built.stdout + built.stderr)
    return binary


_KEEP: list = []


def _run(binary: Path, send="ok", verify="found", retention=0, mode="inc"):
    r = subprocess.run([str(binary), send, verify, str(retention), mode], capture_output=True, text=True, timeout=20,
                       preexec_fn=_no_core_dump)
    assert r.returncode == 0, r.stdout + r.stderr
    return r.stdout.splitlines()


class ReplicateRecvNoForce(unittest.TestCase):
                                                                                             

    @classmethod
    def setUpClass(cls):
        cls.src = (ROOT / "src/modules/backup/backup_scheduler.c").read_text()
        cls.binary = _build_unit(cls.src)
        cls.addClassCleanup(lambda: [b.cleanup() for b in _KEEP])

    def test_recv_has_no_force_flag_full_and_incremental(self):
        for mode in ("inc", "full"):
            lines = _run(self.binary, mode=mode)
            recv = [x for x in lines if x.startswith("RECV ")]
            self.assertEqual(recv, ["RECV sudo zfs recv tank/vms/web"], (mode, lines))

    def test_counterfactual_force_flag_is_detected(self):
        bad = self.src.replace('{ "sudo", "zfs", "recv", dataset, NULL }', '{ "sudo", "zfs", "recv", "-F", dataset, NULL }', 1)
        self.assertNotEqual(bad, self.src)
        lines = _run(_build_unit(bad))
        self.assertTrue(any(x.startswith("RECV ") and " -F " in x for x in lines), lines)

    def test_remote_write_makes_incremental_fail_the_job(self):
        lines = _run(self.binary, send="modified")
        self.assertIn("RESULT ok=0", lines, lines)
        self.assertFalse(any(x.startswith("PRUNE") for x in lines), lines)
        self.assertTrue(any(x.startswith("ERROR ") and "Incremental replication failed" in x for x in lines), lines)
        self.assertTrue(any(x.startswith("ERROR ") and "has been modified since most recent snapshot" in x for x in lines), lines)                   

    def test_broken_pipe_keeps_the_remote_refusal_reason(self):
        lines = _run(self.binary, send="broken", mode="full")
        err = [x for x in lines if x.startswith("ERROR ")]
        self.assertEqual(len(err), 1, lines)
        self.assertIn("Broken pipe", err[0])
        self.assertIn("destination 'tank/vms/web' exists", err[0])
        self.assertIn("exists must specify -F to overwrite it", err[0])                            
        self.assertLessEqual(len(err[0]), 700, err[0])
        self.assertIn("UNLOCK", lines, lines)


if __name__ == "__main__":
    unittest.main()
