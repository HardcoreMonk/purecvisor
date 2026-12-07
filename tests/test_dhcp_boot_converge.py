#!/usr/bin/env python3
                                                                              
                                                                          
                                                                      
                                                                
                                                                         
import os
import re
import resource
import shlex
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CONVERGE = "network_dhcp_converge_on_boot"

PREAMBLE = r'''
#include <gio/gio.h>
#include <glib/gstdio.h>
#include <arpa/inet.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define PCV_LOG_WARN(component, ...) ((void)snprintf(NULL, 0, __VA_ARGS__))
#define PCV_LOG_INFO(component, ...) ((void)snprintf(NULL, 0, __VA_ARGS__))
static long fake_now_ms, exit_after_ms, term_at_ms = -1;
static const char *start_mode;
static gboolean old_alive(void)
{ return !(term_at_ms >= 0 && exit_after_ms >= 0 && fake_now_ms - term_at_ms >= exit_after_ms); }
static void fake_usleep(gulong us) { fake_now_ms += us / 1000; }
static int fake_kill(pid_t pid, int sig)
{
    if (sig != 0) { printf("UNEXPECTED_DIRECT_SIGNAL %d\n", sig); exit(3); }
    if (pid == 4242 && old_alive()) return 0;
    errno = ESRCH;
    return -1;
}
static gboolean fake_get_contents(const gchar *path, gchar **out, gsize *len, GError **error)
{
    if (g_str_has_prefix(path, "/proc/")) {
        if (!g_str_equal(path, "/proc/4242/comm") || !old_alive()) return FALSE;
        *out = g_strdup("dnsmasq\n");
        return TRUE;
    }
    return g_file_get_contents(path, out, len, error);
}
static gboolean pcv_validate_bridge_name(const gchar *s) { return s != NULL; }
static gboolean pcv_spawn_sync_timeout(const gchar * const *argv, gchar **o, gchar **e, guint sec, GError **error)
{
    (void)o; (void)e; (void)sec; (void)error;
    printf("SIGNAL %s %s %s\n", argv[0], argv[1], argv[2]);
    if (term_at_ms < 0) term_at_ms = fake_now_ms;
    return TRUE;
}
static gboolean pcv_spawn_sync(const gchar * const *argv, gchar **o, gchar **e, GError **error)
{
    (void)o; (void)e;
    printf("START %s old_alive=%d\n", argv[0], old_alive());
    if (g_str_equal(start_mode, "start-fails")) {
        g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_FAILED, "dnsmasq exit 2");
        return FALSE;
    }
    return TRUE;
}
static const gchar *pcv_network_rundir(void) { return PCV_NETWORK_RUNDIR; }   /* 시험은 매크로가 임시 디렉터리다 */
#define g_usleep fake_usleep
#define kill fake_kill
#define g_file_get_contents fake_get_contents
'''
MAIN = r'''
#undef g_file_get_contents
int main(int argc, char **argv)
{
    start_mode = argv[1];
    exit_after_ms = atol(argv[2]);
    const char *pid_file = PCV_NETWORK_RUNDIR "/dnsmasq-pcvnat0.pid";
    if (!g_file_set_contents(pid_file, "4242\n", -1, NULL)) return 2;
    GError *error = NULL;
    gboolean ok;
    if (g_str_equal(argv[3], "converge"))
        ok = network_dhcp_converge_on_boot("pcvnat0", "10.0.0.1/24", &error);
    else if (g_str_equal(argv[3], "stop"))
        ok = network_dhcp_stop("pcvnat0", &error);
    else
        ok = network_dhcp_start_ex("pcvnat0", "10.0.0.1/24", TRUE, NULL, &error);
    printf("RESULT ok=%d elapsed_ms=%ld pidfile=%d\n", ok, fake_now_ms, g_file_test(pid_file, G_FILE_TEST_EXISTS));
    if (error) printf("ERROR %s\n", error->message);
    g_clear_error(&error);
    return 0;
}
'''


def _no_core_dump():
    try: resource.setrlimit(resource.RLIMIT_CORE, (1, 1))
    except (ValueError, OSError): resource.setrlimit(resource.RLIMIT_CORE, (0, 0))


def whole_function(source, signature):
    body = source[source.index(signature):]
    return body[:body.index("\n}\n") + 3]


class DhcpBootConverge(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        build = tempfile.TemporaryDirectory(prefix="pcv-dhcp-boot-")
        cls.addClassCleanup(build.cleanup)
        rundir = Path(build.name) / "run"
        rundir.mkdir()
        source = Path(os.environ.get("PCV_DHCP_SOURCE", ROOT / "src/modules/network/network_dhcp.c")).read_text()
        limit = re.search(r"(?m)^#define PCV_DHCP_BOOT_ATTEMPTS \d+.*$", source)
        parts = [f'#define PCV_NETWORK_RUNDIR "{rundir}"', PREAMBLE, whole_function(source, "gboolean network_dhcp_stop("),
                 whole_function(source, "gboolean network_dhcp_start_ex(")]
        if limit:
            parts += [limit.group(), whole_function(source, f"gboolean\n{CONVERGE}(")]
        parts.append(MAIN)
        unit = Path(build.name) / "unit.c"
        unit.write_text("\n".join(parts))
        cls.binary = Path(build.name) / "unit"
        flags = shlex.split(subprocess.check_output(["pkg-config", "--cflags", "--libs", "gio-2.0"], text=True))
        built = subprocess.run([os.environ.get("CC", "gcc-14"), "-std=gnu23", "-D_GNU_SOURCE", "-Wall", "-Wextra", "-Werror",
                                "-Wno-unused-parameter", "-Wno-unused-function", str(unit), "-o", str(cls.binary), *flags],
                               capture_output=True, text=True, timeout=60)
        if built.returncode:
            raise RuntimeError(built.stdout + built.stderr)

    def run_unit(self, exit_after_ms, what="converge", start="ok"):
        result = subprocess.run([str(self.binary), start, str(exit_after_ms), what], capture_output=True, text=True,
                                timeout=20, preexec_fn=_no_core_dump)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        return result.stdout.splitlines()

    def result(self, lines):
        row = next(line for line in lines if line.startswith("RESULT "))
        return {k: int(v) for k, v in (item.split("=") for item in row.split()[1:])}

    def test_slow_previous_dnsmasq_is_waited_for_and_dhcp_comes_back(self):
                                                                              
        once = self.run_unit(2500, what="start")
        self.assertEqual(self.result(once)["ok"], 0, once)
        lines = self.run_unit(2500)
        self.assertEqual(self.result(lines)["ok"], 1, lines)
                                              
        self.assertEqual([line for line in lines if line.startswith("START")], ["START dnsmasq old_alive=0"], lines)

    def test_only_term_is_sent_and_only_to_the_recorded_pid(self):
        lines = self.run_unit(4500)
        self.assertEqual({line for line in lines if line.startswith("SIGNAL")}, {"SIGNAL kill -TERM 4242"}, lines)
        self.assertFalse(any(line.startswith("UNEXPECTED") for line in lines), lines)

    def test_fast_exit_takes_one_attempt(self):
        lines = self.run_unit(100)
        self.assertEqual(self.result(lines)["ok"], 1, lines)
        self.assertEqual(sum(line.startswith("SIGNAL") for line in lines), 1, lines)

    def test_dnsmasq_that_never_exits_fails_after_a_bounded_wait_and_keeps_the_pid_file(self):
        lines = self.run_unit(-1)
        result = self.result(lines)
        self.assertEqual((result["ok"], result["pidfile"]), (0, 1), lines)
        self.assertEqual(sum(line.startswith("SIGNAL") for line in lines), 10, lines)
        self.assertLessEqual(result["elapsed_ms"], 10_000, lines)
        self.assertFalse(any(line.startswith("START") for line in lines), lines)
        self.assertTrue(any("did not stop within 1 second" in line for line in lines), lines)

    def test_a_failure_that_is_not_a_stop_timeout_is_not_retried(self):
        lines = self.run_unit(0, start="start-fails")
        self.assertEqual(self.result(lines)["ok"], 0, lines)
        self.assertEqual(sum(line.startswith("START") for line in lines), 1, lines)

    def test_the_shared_stop_still_gives_up_after_one_second(self):
                                                    
        lines = self.run_unit(2500, what="stop")
        self.assertEqual((self.result(lines)["ok"], self.result(lines)["elapsed_ms"]), (0, 1000), lines)

    def test_bootstrap_uses_the_boot_convergence_and_nothing_else_does(self):
        boot = Path(os.environ.get("PCV_DHCP_BOOTSTRAP_SOURCE", ROOT / "src/bootstrap/pcv_bootstrap_single.c")).read_text()
        code = re.sub(r"/\*.*?\*/|//[^\n]*", "", boot, flags=re.S)
        self.assertEqual(code.count(f"{CONVERGE}("), 1)
        self.assertNotIn("network_dhcp_start_ex(", code)
        users = [str(p.relative_to(ROOT)) for p in (ROOT / "src").rglob("*.c") if f"{CONVERGE}(" in p.read_text()]
        self.assertEqual(sorted(users), ["src/bootstrap/pcv_bootstrap_single.c", "src/modules/network/network_dhcp.c"])


if __name__ == "__main__":
    unittest.main()
