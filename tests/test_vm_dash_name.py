#!/usr/bin/env python3
                                                                                      
                                                                                                                                 
                                                                                
                                                                                             
                                           
                                         
import os
import re
import resource
import shlex
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = Path(os.environ.get("PCV_DASH_ROOT", ROOT)) / "src"
CREATE = SRC / "modules/dispatcher/handler_vm_create.c"
                                        
SITES = [("modules/network/vm_iface.c", "domiflist", "vm_name", 1),
         ("modules/dispatcher/handler_vm_hotplug.c", "domiflist", "name", 1),
         ("modules/backup/backup_scheduler.c", "domfsfreeze", "vm_name", 1),
         ("modules/backup/backup_scheduler.c", "domfsthaw", "vm_name", 1),
         ("modules/daemons/alert_engine.c", "domstate", "vm", 1)]
SITES += [("modules/network/sriov_manager.c", "attach-device", "vm_name", 1),
          ("modules/network/sriov_domain_pci.c", "dumpxml", "vm_name|name", 2),                         
          ("modules/network/sriov_manager.c", "detach-device", "vm_name", 1)]
                                                                       
ARGV = re.compile(r'\{\s*(?:"virsh"|_sriov_virsh_path\(\)|virsh_path),\s*"(domiflist|domfsfreeze|domfsthaw|domstate|attach-device|dumpxml|detach-device)",([^{}]*)NULL\s*\}')
                                                              
NEW_NAME_PATHS = [
    ("modules/dispatcher/handler_vm_rename.c", "new_name", "    if (!pcv_validate_vm_name(old_name) || !pcv_validate_vm_name(new_name)) {", "    if (g_strcmp0(old_name, new_name) == 0) {"),
    ("modules/dispatcher/handler_vm_clone.c", "clone_name", "    if (!pcv_validate_vm_name(source) || !pcv_validate_vm_name(clone_name)) {", "    if (g_strcmp0(source, clone_name) == 0) {"),
    ("modules/dispatcher/handler_vm_ova.c", "name", "    if (!pcv_validate_vm_name(name)) {\n", "    g_autofree gchar *ova_canon = NULL;"),
]


def head_of_create(source: str) -> str:
    start = source.index("void handle_vm_create(PureCVisorDispatcher *self, JsonObject *params,")
    body = source.index("{\n", start) + 2
    return source[body:source.index("    {\n        gboolean exists = FALSE;", body)]


PREAMBLE = r'''
#include <glib.h>
#include <json-glib/json-glib.h>
#include <stdio.h>
#include <string.h>
#define PURE_RPC_ERR_INVALID_PARAMS (-32602)
typedef struct _UdsServer UdsServer;
typedef struct _GSocketConnection GSocketConnection;
static gchar *pure_rpc_build_error_response(const gchar *id, gint code, const gchar *msg)
{ (void)id; return g_strdup_printf("%d %s", code, msg); }
static void pure_uds_server_send_response(UdsServer *s, GSocketConnection *c, const gchar *r)
{ (void)s; (void)c; printf("%s\n", r); }
'''
MAIN_HEAD = r'''
static void head(JsonObject *params, const gchar *rpc_id, UdsServer *server, GSocketConnection *connection)
{
'''
MAIN_TAIL = r'''
    printf("PASS\n");
}
int main(int argc, char **argv)
{
    for (int i = 1; i < argc; i++) {
        JsonObject *p = json_object_new();
        json_object_set_string_member(p, "name", argv[i]);
        head(p, "1", NULL, NULL);
        json_object_unref(p);
    }
    return 0;
}
'''


def _no_core_dump():
    try: resource.setrlimit(resource.RLIMIT_CORE, (1, 1))
    except (ValueError, OSError): resource.setrlimit(resource.RLIMIT_CORE, (0, 0))


DISPATCH_STUB = r'''
static void pcv_disp_send_rpc_error(UdsServer *s, GSocketConnection *c, const gchar *id, gint code, const gchar *msg)
{ (void)s; (void)c; (void)id; printf("%d %s\n", code, msg); }
'''


class VmDashName(unittest.TestCase):
    def run_unit(self, program, names):
        with tempfile.TemporaryDirectory(prefix="pcv-dash-name-") as tmp:
            unit = Path(tmp) / "unit.c"
            unit.write_text(program)
            flags = shlex.split(subprocess.check_output(["pkg-config", "--cflags", "--libs", "glib-2.0", "json-glib-1.0"], text=True))
            binary = Path(tmp) / "unit"
            built = subprocess.run([os.environ.get("CC", "gcc-14"), "-std=gnu23", "-D_GNU_SOURCE", "-Wall", "-Wextra", "-Werror",
                                    "-Wno-unused-parameter", "-Wno-unused-function", str(unit), "-o", str(binary), *flags],
                                   capture_output=True, text=True, timeout=60)
            self.assertEqual(built.returncode, 0, built.stdout + built.stderr)
            return subprocess.run([str(binary), *names], capture_output=True, text=True, timeout=20, check=True,
                                  preexec_fn=_no_core_dump).stdout.splitlines()

    def test_create_rejects_leading_dash_and_keeps_other_rules(self):
        validate = (SRC / "utils/pcv_validate.c").read_text()

        def c_function(head: str) -> str:
            start = validate.index(head)
            return validate[start:validate.index("\n}\n", start) + 3]

        helpers = [c_function(h) for h in ("static gboolean is_safe_token(", "gboolean pcv_validate_vm_name(",
                                           "gboolean pcv_validate_is_uuid_like(", "gboolean pcv_validate_new_vm_name(")]
        names = ["-web", "--all", "-8c1f5a3e2b4d4e6f9a0b1c2d3e4f5a6b", "web-01", "a-", "_a",
                 "8c1f5a3e-2b4d-4e6f-9a0b-1c2d3e4f5a6b"]
        lines = self.run_unit("\n".join([PREAMBLE, "#define PCV_MAX_VM_NAME 64", *helpers, MAIN_HEAD,
                                         head_of_create(CREATE.read_text()), MAIN_TAIL]), names)
        dash = "-32602 VM name must not start with '-'"
        self.assertEqual(dict(zip(names, lines)), {
            "-web": dash, "--all": dash, "-8c1f5a3e2b4d4e6f9a0b1c2d3e4f5a6b": dash,
            "web-01": "PASS", "a-": "PASS", "_a": "PASS",
            "8c1f5a3e-2b4d-4e6f-9a0b-1c2d3e4f5a6b": "-32602 VM name must not look like a UUID"})
        self.assertEqual(len(lines), len(names))

    def test_rename_clone_and_import_reject_leading_dash_with_their_own_message(self):
        validate = (SRC / "utils/pcv_validate.c").read_text()

        def c_function(head: str) -> str:
            start = validate.index(head)
            return validate[start:validate.index("\n}\n", start) + 3]

        helpers = [c_function(h) for h in ("static gboolean is_safe_token(", "gboolean pcv_validate_vm_name(",
                                           "gboolean pcv_validate_is_uuid_like(", "gboolean pcv_validate_new_vm_name(")]
        names = ["-web", "--all", "-8c1f5a3e2b4d4e6f9a0b1c2d3e4f5a6b", "web-01", "8c1f5a3e-2b4d-4e6f-9a0b-1c2d3e4f5a6b"]
        for rel, var, begin, finish in NEW_NAME_PATHS:
            source = (SRC / rel).read_text()
            start = source.index(begin)
            segment = source[start:source.index(finish, start)]
            others = "".join(f'    const gchar *{o} = "existing-vm"; (void){o};\n' for o in ("old_name", "source") if o != var)
            program = "\n".join([PREAMBLE, DISPATCH_STUB, "#define PCV_MAX_VM_NAME 64", *helpers, MAIN_HEAD,
                                 others, f'    const gchar *{var} = json_object_get_string_member(params, "name");',
                                 segment, MAIN_TAIL])
            with self.subTest(path=rel):
                lines = self.run_unit(program, names)
                dash = "-32602 VM name must not start with '-'"
                self.assertEqual(lines, [dash, dash, dash, "PASS", "-32602 VM name must not look like a UUID"])

    def test_shared_new_name_rule_rejects_dash_but_lookup_rule_does_not(self):
                                                        
        validate = (SRC / "utils/pcv_validate.c").read_text()

        def c_function(head: str) -> str:
            start = validate.index(head)
            return validate[start:validate.index("\n}\n", start) + 3]

        self.assertIn("name[0] != '-'", c_function("gboolean pcv_validate_new_vm_name("))
        self.assertNotIn("'-'", c_function("gboolean pcv_validate_vm_name("))

    def test_virsh_calls_end_options_before_the_vm_name(self):
        found = []
        for rel, command, var, count in SITES:
            argvs = [m for m in ARGV.finditer((SRC / rel).read_text()) if m.group(1) == command]
            self.assertEqual(len(argvs), count, f"{rel} {command}")
            for m in argvs:
                words = [w.strip() for w in m.group(2).split(",") if w.strip()]
                with self.subTest(site=f"{rel} {command}"):
                    end = words.index('"--"') if '"--"' in words else -1
                    self.assertGreaterEqual(end, 0, words)
                    self.assertIn(words[end + 1], var.split("|"))                            
                    self.assertTrue(all(w.startswith('"--') for w in words[:end]), words)                 
                    self.assertFalse(any(w.startswith('"--') for w in words[end + 1:]), words)
                found.append((command, words))
        virsh = shutil.which("virsh")
        if virsh is None:
            self.skipTest("virsh 가 없어 argv 모양만 확인했다")
        for command, words in found:
            for name in ("--all", "--config", "--inactive", "--help"):
                end = words.index('"--"')
                argv = [virsh, "-c", "test:///default", command, *(w.strip('"') for w in words[:end + 1]), name,
                        *("/nonexistent/pcv-dash.xml" for _ in words[end + 2:])]
                out = subprocess.run(argv, capture_output=True, text=True, timeout=30,
                                     env={**os.environ, "LC_ALL": "C"})
                with self.subTest(command=command, name=name):
                    self.assertIn(f"failed to get domain '{name}'", out.stderr, out.stdout[:200])


if __name__ == "__main__":
    unittest.main()
