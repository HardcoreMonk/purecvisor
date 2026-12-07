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
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#define UDS_LOG_DOM "uds_server"
#define PCV_LOG_ERROR(component, ...) ((void)snprintf(NULL, 0, __VA_ARGS__))
static int fake_uid, fake_fail;
static int fake_getsockopt(int fd, int level, int name, void *value, socklen_t *len)
{
    if (fd != 7 || level != SOL_SOCKET || name != SO_PEERCRED || *len < sizeof(struct ucred)) { errno = EINVAL; return -1; }
    struct ucred *cred = value;
    cred->pid = 1; cred->uid = (uid_t)fake_uid; cred->gid = 0;   /* 실패해도 버퍼에는 uid 0 이 남을 수 있다 */
    if (fake_fail) { errno = ENOTSOCK; return -1; }
    return 0;
}
#define getsockopt fake_getsockopt
'''
MAIN = r'''
int main(int argc, char **argv)
{
    if (g_str_equal(argv[1], "cors"))
        printf("%d\n", pcv_rest_cors_origin_allowed(argc > 2 && argv[2][0] != '-' ? argv[2] : NULL,
                                                    argc > 3 && argv[3][0] != '-' ? argv[3] : NULL));
    else if (g_str_equal(argv[1], "secret")) {
        gchar *body = NULL; gsize len = 0;
        if (!g_file_get_contents(argv[2], &body, &len, NULL)) return 2;
        printf("%d\n", pcv_rest_body_has_secret(body, len));
        g_free(body);
    } else {
        fake_uid = atoi(argv[2]); fake_fail = atoi(argv[3]);
        printf("%d\n", _uds_peer_is_root(7));
    }
    return 0;
}
'''
SECRET_KEYS = ["password", "passwd", "secret", "api_key", "apikey", "token", "chap_password", "jwt_secret",
               "private_key", "credential", "totp", "recovery_code", "webhook", "user_data"]


def _no_core_dump():
    try: resource.setrlimit(resource.RLIMIT_CORE, (1, 1))
    except (ValueError, OSError): resource.setrlimit(resource.RLIMIT_CORE, (0, 0))


def _source(env, rel):
    return Path(os.environ.get(env, ROOT / rel)).read_text()


class SecurityDecisions(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        build = tempfile.TemporaryDirectory(prefix="pcv-sec-decide-")
        cls.addClassCleanup(build.cleanup)
        cls.dir = Path(build.name)
        uds = _source("PCV_SEC_UDS_SOURCE", "src/api/uds_server.c")
        peer = uds[uds.index("static gboolean _uds_peer_is_root(int fd)"):]
        parts = [PREAMBLE,
                 extract_function(_source("PCV_SEC_CORS_SOURCE", "src/api/rest_request_auth.c"), "pcv_rest_cors_origin_allowed"),
                 extract_function(_source("PCV_SEC_BODY_SOURCE", "src/api/rest_request.c"), "pcv_rest_body_has_secret"),
                 peer[:peer.index("\n}\n") + 3], MAIN]
        unit = cls.dir / "unit.c"
        unit.write_text("\n".join(parts))
        cls.binary = cls.dir / "unit"
        flags = shlex.split(subprocess.check_output(["pkg-config", "--cflags", "--libs", "gio-2.0"], text=True))
        built = subprocess.run([os.environ.get("CC", "gcc-14"), "-std=gnu23", "-D_GNU_SOURCE", "-Wall", "-Wextra", "-Werror",
                                "-Wno-unused-parameter", str(unit), "-o", str(cls.binary), *flags],
                               capture_output=True, text=True, timeout=60)
        if built.returncode:
            raise RuntimeError(built.stdout + built.stderr)

    def decide(self, *args):
        result = subprocess.run([str(self.binary), *args], capture_output=True, text=True, timeout=20,
                                preexec_fn=_no_core_dump)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        return result.stdout.strip() == "1"

                                                                      
    def test_cors_allows_loopback_and_the_exact_host_only(self):
        for origin, host in (("https://localhost", "-"), ("http://127.0.0.1:8080", "node.example:443"),
                             ("https://node.example", "node.example"), ("https://node.example:8443", "node.example:443")):
            with self.subTest(origin=origin, host=host):
                self.assertTrue(self.decide("cors", origin, host))

    def test_cors_rejects_lookalike_and_foreign_origins(self):
                                               
        for origin in ("https://evilnode.example", "https://node.example.evil.test", "https://sub.node.example",
                       "https://example", "https://localhost.evil.test", "https://127.0.0.1.evil.test",
                       "https://node.example@evil.test", "https://evil.test/https://node.example",
                       "node.example", "https://", ""):
            with self.subTest(origin=origin):
                self.assertFalse(self.decide("cors", origin or "-", "node.example"))

    def test_cors_without_a_host_header_allows_only_loopback(self):
        self.assertFalse(self.decide("cors", "https://node.example", "-"))
        self.assertFalse(self.decide("cors", "-", "node.example"))

                                                                
    def has_secret(self, text):
        path = self.dir / "body"
        path.write_text(text)
        return self.decide("secret", str(path))

    def test_every_secret_key_masks_the_body_in_any_letter_case(self):
        for key in SECRET_KEYS:
            with self.subTest(key=key):
                self.assertTrue(self.has_secret('{"params":{"%s":"v"}}' % key))
                self.assertTrue(self.has_secret('{"params":{"%s":"v"}}' % key.upper()))

    def test_ordinary_body_is_not_masked_and_a_late_key_inside_the_logged_window_is(self):
        self.assertFalse(self.has_secret('{"method":"vm.list","params":{}}'))
        self.assertTrue(self.has_secret('{"pad":"' + "a" * 4000 + '","password":"v"}'))

                                                                      
    def test_uds_peer_must_be_root(self):
        self.assertTrue(self.decide("uds", "0", "0"))
        for uid in ("1", "1000", "65534"):
            with self.subTest(uid=uid):
                self.assertFalse(self.decide("uds", uid, "0"))

    def test_uds_peer_lookup_failure_is_a_refusal(self):
        self.assertFalse(self.decide("uds", "0", "1"))


if __name__ == "__main__":
    unittest.main()
