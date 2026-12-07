#!/usr/bin/env python3
                                                                       
                                                                                      
                                                                                            
                                                                  
                          
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

                          
MUTATIONS = [
    ("tls-old-versions", "tls_min_version", "src/utils/pcv_tls.c",
     'tls_priority = "NORMAL:-VERS-ALL:+VERS-TLS1.2:+VERS-TLS1.3";',
     'tls_priority = "NORMAL:-VERS-ALL:+VERS-TLS1.0:+VERS-TLS1.1:+VERS-TLS1.2:+VERS-TLS1.3";'),
    ("tls-keeps-old-env", "tls_min_version", "src/utils/pcv_tls.c",
     'g_setenv("G_TLS_GNUTLS_PRIORITY", tls_priority, TRUE);', 'g_setenv("G_TLS_GNUTLS_PRIORITY", tls_priority, FALSE);'),
    ("mtls-none", "mtls_wiring", "src/api/rest_transport.c",
     "want_require ? G_TLS_AUTHENTICATION_REQUIRED\n                     : G_TLS_AUTHENTICATION_REQUESTED);",
     "G_TLS_AUTHENTICATION_NONE);"),
    ("mtls-never-required", "mtls_wiring", "src/api/rest_transport.c",
     "want_require ? G_TLS_AUTHENTICATION_REQUIRED\n                     : G_TLS_AUTHENTICATION_REQUESTED);",
     "G_TLS_AUTHENTICATION_REQUESTED);"),
    ("password-refusal-falls-through", "password_policy", "src/modules/dispatcher/handler_auth.c",
     "pw_reason ? pw_reason : \"Password does not meet complexity policy\");\n        pure_uds_server_send_response(server, connection, resp);\n        g_free(resp);\n        return;\n    }\n",
     "pw_reason ? pw_reason : \"Password does not meet complexity policy\");\n        g_free(resp);\n    }\n"),
    ("password-condition-defeated", "password_policy", "src/modules/dispatcher/handler_auth.c",
     "if (!pcv_validate_password_complexity(password, &pw_reason)) {",
     "if (!pcv_validate_password_complexity(password, &pw_reason) && FALSE) {"),
    ("ssrf-condition-defeated", "ssrf_target_guard", "src/modules/daemons/alert_engine.c",
     "if (!pcv_url_target_allowed(url, &ssrf_err)) {", "if (!pcv_url_target_allowed(url, &ssrf_err) && 0) {"),
    ("ssrf-result-ignored-outside-listed-files", "ssrf_target_guard", "src/modules/daemons/update_check.c",
     "if (!pcv_url_target_allowed(G.url, &ssrf_err)) {", "(void)pcv_url_target_allowed(G.url, &ssrf_err);\n    if (0) {"),
    ("audit-fail-open", "audit_hashchain", "src/main.c",
     "audit_error ? audit_error->message : \"unknown error\");\n            g_clear_error(&audit_error);\n            return 1;\n        }\n",
     "audit_error ? audit_error->message : \"unknown error\");\n            g_clear_error(&audit_error);\n        }\n"),
    ("uds-result-ignored", "uds_authz", "src/api/uds_server.c",
     "    if (!_uds_peer_is_root(peer_fd)) {\n        g_io_stream_close(G_IO_STREAM(connection), NULL, NULL);\n        return TRUE;\n    }",
     "    if (!_uds_peer_is_root(peer_fd)) {\n    }"),
    ("uds-refusal-without-close", "uds_authz", "src/api/uds_server.c",
     "    if (!_uds_peer_is_root(client_fd)) {\n        close(client_fd);\n", "    if (!_uds_peer_is_root(client_fd)) {\n"),
    ("csp-any-source", "security_headers", "src/api/rest_internal.h",
     "\"default-src 'self'; script-src 'self' 'unsafe-inline'; \" \\",
     "\"default-src *; script-src * 'unsafe-inline' 'unsafe-eval'; \" \\"),
    ("frame-options-allow-all", "security_headers", "src/api/rest_public.c",
     'soup_message_headers_replace(rh, "X-Frame-Options", "SAMEORIGIN");',
     'soup_message_headers_replace(rh, "X-Frame-Options", "ALLOWALL");'),
]


class GateStrength(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory(prefix="pcv-gate-strength-")
        cls.addClassCleanup(tmp.cleanup)
        cls.root = Path(tmp.name)
        ignore = shutil.ignore_patterns("*.o", "*.d", "__pycache__")
        for name in ("src", "scripts"):
            shutil.copytree(ROOT / name, cls.root / name, ignore=ignore)

    def gate(self, name):
        return subprocess.run(["python3", str(self.root / f"scripts/check_{name}.py")], capture_output=True,
                              text=True, timeout=120)

    def test_gates_pass_on_the_unchanged_copy(self):
        for name in sorted({m[1] for m in MUTATIONS}):
            with self.subTest(gate=name):
                result = self.gate(name)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_every_weakening_mutation_is_rejected(self):
        for label, gate, rel, old, new in MUTATIONS:
            with self.subTest(mutation=label):
                target = self.root / rel
                original = target.read_text()
                self.assertEqual(original.count(old), 1, f"{label}: 변조 자리를 찾지 못함 — 생산 코드가 바뀌었다")
                target.write_text(original.replace(old, new))
                try:
                    result = self.gate(gate)
                    self.assertEqual(result.returncode, 1, f"{label}: 게이트가 약화를 통과시켰다\n{result.stdout}{result.stderr}")
                finally:
                    target.write_text(original)


if __name__ == "__main__":
    unittest.main()
